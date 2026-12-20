// Source-level, type-checker-resolved routine navigation. IDs are local to a model.
static std::string blueprintSignature(const Routine& routine) {
	std::ostringstream out;
	out << routine.name;
	if (!routine.genericParameters.empty()) {
		out << '<';
		for (std::size_t i = 0; i < routine.genericParameters.size(); ++i) {
			if (i) out << ',';
			const auto& parameter = routine.genericParameters[i];
			if (parameter.isConst) out << "const ";
			out << parameter.name;
			if (parameter.isConst) out << ':' << parameter.constType;
		}
		out << '>';
	}
	out << '(';
	for (std::size_t i = 0; i < routine.parameters.size(); ++i) {
		if (i) out << ',';
		out << routine.parameters[i].mode << ' ' << routine.parameters[i].typeName;
	}
	if (routine.isVariadic) out << (routine.parameters.empty() ? "..." : ",...");
	out << ") -> " << routine.returnType;
	return out.str();
}

static std::string blueprintEntityIdentity(const std::string& kind, const std::string& owner,
	const std::string& name, const SourceLocation& location) {
	return owner + '\x1f' + kind + '\x1f' + name + '\x1f' + location.file + '\x1f' +
		std::to_string(location.line) + '\x1f' + std::to_string(location.column);
}

static SKMBlueprint buildBlueprint(const Program& program, const SemanticAnalysisResult& analysis) {
	std::vector<const Routine*> routines;
	for (const auto& routine : program.routines) routines.push_back(&routine);
	struct PendingRelation {
		std::string source, targetIdentity, targetName, kind, evidence;
		std::vector<std::string> targetKinds;
		SourceLocation location;
	};
	SKMBlueprint graph;
	std::vector<PendingRelation> pendingRelations;
	std::unordered_map<const Routine*, std::size_t> routineIds;
	std::unordered_set<const Routine*> capsuleMethods;
	auto addEntity = [&](const std::string& kind, const std::string& owner, const std::string& name,
		const SourceLocation& location, std::string detail = {}) {
		const auto identity = blueprintEntityIdentity(kind, owner, name, location);
		graph.declarations.push_back({ identity, kind, name, owner, std::move(detail), location });
		return identity;
	};
	auto addRelation = [&](std::string source, std::string targetIdentity, std::string targetName,
		std::vector<std::string> targetKinds, std::string kind, std::string evidence, SourceLocation location) {
		pendingRelations.push_back({ std::move(source), std::move(targetIdentity), std::move(targetName),
			std::move(kind), std::move(evidence), std::move(targetKinds), std::move(location) });
	};
	std::function<void(const std::vector<Declaration>&, const std::string&, const std::string&)> collect =
		[&](const auto& items, const std::string& owner, const std::string& parentIdentity) {
		for (const auto& item : items) std::visit([&](const auto& node) {
			using T = std::decay_t<decltype(node)>;
			if constexpr (std::is_same_v<T, Routine>) routines.push_back(&node);
			else if constexpr (std::is_same_v<T, ForeignDecl>) routines.push_back(&node.routine);
			else if constexpr (std::is_same_v<T, ModuleDecl>) {
				const auto identity = addEntity("module", owner, node.name, node.location);
				if (!parentIdentity.empty()) addRelation(parentIdentity, identity, {}, {}, "contains", "nested module declaration", node.location);
				const auto nestedOwner = owner.empty() ? node.name : owner + "::" + node.name;
				collect(node.declarations, nestedOwner, identity);
			}
			else if constexpr (std::is_same_v<T, RecordDecl> || std::is_same_v<T, EnumDecl> ||
				std::is_same_v<T, UnionDecl> || std::is_same_v<T, VariantDecl>) {
				const auto identity = addEntity("nominal", owner, node.name, node.location);
				if (!parentIdentity.empty()) addRelation(parentIdentity, identity, {}, {}, "contains", "nominal declaration", node.location);
			}
			else if constexpr (std::is_same_v<T, ChapterDecl>) {
				const auto identity = addEntity("chapter", owner, node.name, node.location);
				if (!parentIdentity.empty()) addRelation(parentIdentity, identity, {}, {}, "contains", "Chapter declaration", node.location);
				if (!node.baseType.empty()) addRelation(identity, {}, node.baseType, { "chapter" }, "inherits", "source-declared Chapter base", node.location);
				for (const auto& member : node.members) std::visit([&](const auto& part) {
					using Member = std::decay_t<decltype(part)>;
					const std::string name = [&]() {
						if constexpr (std::is_same_v<Member, ChapterField>) return part.field.name;
						else return part.routine.name;
					}();
					const SourceLocation location = [&]() {
						if constexpr (std::is_same_v<Member, ChapterField>) return part.field.location;
						else return part.routine.location;
					}();
					const std::string detail = [&]() {
						if constexpr (std::is_same_v<Member, ChapterField>)
							return part.access + (part.isMutable ? " var " : " let ") + part.field.typeName + (part.initializer ? " initialized" : "");
						else return part.access + (part.isStatic ? " static " : " ") + (part.isOverride ? "override " : "") + blueprintSignature(part.routine);
					}();
					const auto child = addEntity(std::is_same_v<Member, ChapterField> ? "chapter-field" : "chapter-method",
						owner + "::chapter:" + node.name, name, location, detail);
					addRelation(identity, child, {}, {}, "declares", "ordered Chapter member", location);
				}, member);
			}
			else if constexpr (std::is_same_v<T, CapsuleDecl>) {
				const auto identity = addEntity("capsule", owner, node.name, node.location);
				if (!parentIdentity.empty()) addRelation(parentIdentity, identity, {}, {}, "contains", "Capsule declaration", node.location);
				if (!node.inheritance.empty()) addRelation(identity, {}, node.inheritance, { "capsule", "chapter" }, "inherits", "source-declared Capsule base", node.location);
				for (const auto& field : node.fields) {
					const auto child = addEntity("capsule-field", owner + "::capsule:" + node.name, field.name, field.location, field.typeName);
					addRelation(identity, child, {}, {}, "declares", "Capsule field declaration", field.location);
				}
				for (const auto& method : node.methods) {
					capsuleMethods.insert(&method);
					const auto child = addEntity("capsule-method", owner + "::capsule:" + node.name, method.name, method.location, blueprintSignature(method));
					addRelation(identity, child, {}, {}, "declares", "Capsule method declaration", method.location);
				}
				for (std::size_t i = 0; i < node.policies.size(); ++i) {
					const auto child = addEntity("capsule-policy", owner + "::capsule:" + node.name, "policy-" + std::to_string(i + 1), node.location, node.policies[i]);
					addRelation(identity, child, {}, {}, "policy", "source-declared Capsule policy", node.location);
				}
				for (std::size_t i = 0; i < node.contracts.size(); ++i) {
					const auto child = addEntity("capsule-contract", owner + "::capsule:" + node.name, "contract-" + std::to_string(i + 1), node.location, node.contracts[i]);
					addRelation(identity, child, {}, {}, "contract", "source-declared Capsule contract", node.location);
				}
			}
			else if constexpr (std::is_same_v<T, FamilyDecl>) {
				const auto identity = addEntity("family", owner, node.name, node.location);
				if (!parentIdentity.empty()) addRelation(parentIdentity, identity, {}, {}, "contains", "Family declaration", node.location);
				for (const auto& member : node.members)
					addRelation(identity, {}, member, { "nominal", "chapter", "capsule" }, "member", "source-declared family membership", node.location);
				for (std::size_t i = 0; i < node.contracts.size(); ++i) {
					const auto child = addEntity("family-contract", owner + "::family:" + node.name, "contract-" + std::to_string(i + 1), node.location, node.contracts[i]);
					addRelation(identity, child, {}, {}, "contract", "source-declared Family contract", node.location);
				}
			}
			else if constexpr (std::is_same_v<T, ChainDecl>) {
				const auto identity = addEntity("chain", owner, node.name, node.location);
				if (!parentIdentity.empty()) addRelation(parentIdentity, identity, {}, {}, "contains", "Chain declaration", node.location);
				std::unordered_map<std::string, std::size_t> stageIndexes;
				std::unordered_map<std::string, std::size_t> stageCounts;
				std::vector<std::string> stageIdentities;
				stageIdentities.reserve(node.stages.size());
				for (std::size_t i = 0; i < node.stages.size(); ++i) {
					const auto& stage = node.stages[i];
					const auto child = addEntity("chain-stage", owner + "::chain:" + node.name, stage.name, stage.location);
					stageIdentities.push_back(child);
					stageIndexes.emplace(stage.name, i);
					++stageCounts[stage.name];
					addRelation(identity, child, {}, {}, "stage", "source-declared Chain stage", stage.location);
				}
				for (std::size_t i = 0; i < node.stages.size(); ++i) for (const auto& dependency : node.stages[i].dependencies) {
					const auto target = stageIndexes.find(dependency);
					if (target != stageIndexes.end() && stageCounts[dependency] == 1)
						addRelation(stageIdentities[i], stageIdentities[target->second], {}, {}, "depends-on",
							"source-declared stage dependency", node.stages[i].location);
				}
			}
		}, item.node);
	};
	collect(program.declarations, {}, {});
	std::stable_sort(routines.begin(), routines.end(), [](const Routine* a, const Routine* b) {
		return std::tuple(a->specializationOwner, blueprintSignature(*a), a->location.file, a->location.line, a->location.column) <
			std::tuple(b->specializationOwner, blueprintSignature(*b), b->location.file, b->location.line, b->location.column);
	});
	for (const auto* routine : routines) {
		routineIds.emplace(routine, graph.routines.size());
		const auto effects = analysis.resolvedDeclarationEffects.find(routine);
		if (effects == analysis.resolvedDeclarationEffects.end())
			throw std::runtime_error("SAGE blueprint: routine is missing effect facts");
		graph.routines.push_back({ routine->name, routine->specializationOwner, blueprintSignature(*routine), routine->location, routine->isForeign, effects->second });
	}
	for (const auto& [call, resolved] : analysis.resolvedRoutineCalls) {
		const auto callee = routineIds.find(resolved.declaration);
		if (!call || callee == routineIds.end())
			throw std::runtime_error("SAGE blueprint: resolved call refers to a missing declaration or call site");
		if (!resolved.caller || capsuleMethods.contains(resolved.caller)) {
			++graph.omittedNonRoutineCalls;
			continue;
		}
		const auto caller = routineIds.find(resolved.caller);
		if (caller == routineIds.end())
			throw std::runtime_error("SAGE blueprint: resolved call refers to a missing caller");
		graph.calls.push_back({ caller->second, callee->second, call->location });
	}
	std::sort(graph.calls.begin(), graph.calls.end(), [](const auto& a, const auto& b) {
		return std::tie(a.caller, a.callee, a.location.file, a.location.line, a.location.column) <
			std::tie(b.caller, b.callee, b.location.file, b.location.line, b.location.column);
	});
	std::stable_sort(graph.declarations.begin(), graph.declarations.end(), [](const auto& a, const auto& b) {
		return std::tie(a.owner, a.kind, a.name, a.location.file, a.location.line, a.location.column) <
			std::tie(b.owner, b.kind, b.name, b.location.file, b.location.line, b.location.column);
	});
	std::unordered_map<std::string, std::size_t> entityIds;
	for (std::size_t i = 0; i < graph.declarations.size(); ++i) entityIds.emplace(graph.declarations[i].identity, i);
	auto resolveEntity = [&](const std::string& name, const std::vector<std::string>& kinds) -> std::optional<std::size_t> {
		std::optional<std::size_t> match;
		for (std::size_t i = 0; i < graph.declarations.size(); ++i) {
			const auto& entity = graph.declarations[i];
			if (!kinds.empty() && std::find(kinds.begin(), kinds.end(), entity.kind) == kinds.end()) continue;
			const bool exact = entity.name == name || (!entity.owner.empty() && entity.owner + "::" + entity.name == name);
			const bool mangledSuffix = entity.name.size() > name.size() && entity.name.ends_with("_" + name);
			if (exact || mangledSuffix) {
				if (match) return std::nullopt;
				match = i;
			}
		}
		return match;
	};
	for (const auto& pending : pendingRelations) {
		const auto source = entityIds.find(pending.source);
		if (source == entityIds.end()) throw std::runtime_error("SAGE blueprint: relation source is missing");
		std::optional<std::size_t> target;
		if (!pending.targetIdentity.empty()) {
			const auto found = entityIds.find(pending.targetIdentity);
			if (found != entityIds.end()) target = found->second;
		}
		else target = resolveEntity(pending.targetName, pending.targetKinds);
		if (target) graph.relations.push_back({ source->second, *target, pending.kind, pending.evidence, pending.location });
	}
	std::sort(graph.relations.begin(), graph.relations.end(), [](const auto& a, const auto& b) {
		return std::tie(a.source, a.kind, a.target, a.location.file, a.location.line, a.location.column) <
			std::tie(b.source, b.kind, b.target, b.location.file, b.location.line, b.location.column);
	});
	return graph;
}

static std::size_t blueprintSelect(const SKMBlueprint& graph, const std::string& selector) {
	if (selector.size() > 1 && selector.front() == '#') {
		std::size_t id = 0;
		const auto parsed = std::from_chars(selector.data() + 1, selector.data() + selector.size(), id);
		if (parsed.ec != std::errc{} || parsed.ptr != selector.data() + selector.size() || id == 0 || id > graph.routines.size())
			throw std::runtime_error("SAGE blueprint: invalid routine ID: " + selector);
		return id - 1;
	}
	std::optional<std::size_t> selected;
	for (std::size_t i = 0; i < graph.routines.size(); ++i) {
	 const auto& routine = graph.routines[i];
	 const bool exactName = routine.name == selector;
	 const bool moduleSuffix = !routine.owner.empty() && routine.name.size() > selector.size() &&
	  routine.name.ends_with("_" + selector);
	 if (exactName || moduleSuffix) {
	  if (selected) throw std::runtime_error("SAGE blueprint: ambiguous routine name '" + selector + "'; select a #ID from the blueprint");
	  selected = i;
	 }
	}
	if (!selected) throw std::runtime_error("SAGE blueprint: unknown routine: " + selector);
	return *selected;
}

static std::optional<std::vector<std::size_t>> blueprintShortestPath(const SKMBlueprint& graph, std::size_t start, std::size_t target) {
	if (start >= graph.routines.size() || target >= graph.routines.size())
		throw std::runtime_error("SAGE blueprint: route endpoint is out of range");
	std::vector<std::vector<std::size_t>> outgoing(graph.routines.size());
	for (std::size_t i = 0; i < graph.calls.size(); ++i) {
		const auto& edge = graph.calls[i];
		if (edge.caller >= outgoing.size() || edge.callee >= outgoing.size())
			throw std::runtime_error("SAGE blueprint: invalid call edge");
		outgoing[edge.caller].push_back(i);
	}
	const auto missing = graph.calls.size();
	std::vector<std::size_t> previous(graph.routines.size(), missing), queue{ start };
	std::vector<bool> visited(graph.routines.size());
	visited[start] = true;
	for (std::size_t pos = 0; pos < queue.size() && !visited[target]; ++pos)
		for (const auto edgeIndex : outgoing[queue[pos]]) {
			const auto destination = graph.calls[edgeIndex].callee;
			if (!visited[destination]) {
				visited[destination] = true;
				previous[destination] = edgeIndex;
				queue.push_back(destination);
			}
		}
	if (!visited[target]) return std::nullopt;
	std::vector<std::size_t> path;
	for (auto node = target; node != start; node = graph.calls[previous[node]].caller)
		path.push_back(previous[node]);
	std::reverse(path.begin(), path.end());
	return path;
}

static void blueprintLocation(std::ostream& out, const SourceLocation& location) {
	if (!location.file.empty()) out << location.file << ':';
	out << location.line << ':' << location.column;
}

static std::string blueprintToString(const SKMBlueprint& graph) {
	std::ostringstream out;
	out << "source blueprint: " << graph.routines.size() << " routines, " << graph.calls.size() << " resolved call sites\n";
	out << "  Direct resolved routine calls only; indirect/closure calls, builtins, and runtime reachability are not modeled.\n";
	out << "  Resolved calls outside the routine graph omitted: " << graph.omittedNonRoutineCalls << "\n";
	for (std::size_t i = 0; i < graph.routines.size(); ++i) {
		const auto& routine = graph.routines[i];
		out << "  #" << i + 1 << ' ' << routine.signature;
		if (!routine.owner.empty()) out << " owner=" << routine.owner;
		if (routine.foreign) out << " [foreign]";
		out << " known-effects=[";
		bool first = true;
		for (const auto& effect : routine.knownEffects) { if (!first) out << ','; first = false; out << effect; }
		out << "] at "; blueprintLocation(out, routine.location); out << '\n';
	}
	for (const auto& edge : graph.calls) {
		out << "  #" << edge.caller + 1 << " -> #" << edge.callee + 1 << " at ";
		blueprintLocation(out, edge.location); out << '\n';
	}
	out << "declaration blueprint: " << graph.declarations.size() << " entities, " << graph.relations.size() << " resolved relations\n";
	out << "  Entity routes are source-declared structural links, not execution, authority, isolation, or proof paths.\n";
	for (std::size_t i = 0; i < graph.declarations.size(); ++i) {
		const auto& entity = graph.declarations[i];
		out << "  d#" << i + 1 << ' ' << entity.kind << ' ' << entity.name;
		if (!entity.owner.empty()) out << " owner=" << entity.owner;
		if (!entity.detail.empty()) out << " detail=[" << entity.detail << ']';
		out << " at "; blueprintLocation(out, entity.location); out << '\n';
	}
	for (const auto& relation : graph.relations) {
		out << "  d#" << relation.source + 1 << " -" << relation.kind << "-> d#" << relation.target + 1
			<< " [" << relation.evidence << "] at ";
		blueprintLocation(out, relation.location); out << '\n';
	}
	return out.str();
}

static std::size_t blueprintSelectEntity(const SKMBlueprint& graph, const std::string& selector) {
	if (selector.size() > 2 && selector.starts_with("d#")) {
		std::size_t id = 0;
		const auto parsed = std::from_chars(selector.data() + 2, selector.data() + selector.size(), id);
		if (parsed.ec != std::errc{} || parsed.ptr != selector.data() + selector.size() || id == 0 || id > graph.declarations.size())
			throw std::runtime_error("SAGE blueprint: invalid declaration ID: " + selector);
		return id - 1;
	}
	const auto separator = selector.find(':');
	const std::string kind = separator == std::string::npos ? std::string{} : selector.substr(0, separator);
	const std::string name = separator == std::string::npos ? selector : selector.substr(separator + 1);
	std::optional<std::size_t> selected;
	for (std::size_t i = 0; i < graph.declarations.size(); ++i) {
		const auto& entity = graph.declarations[i];
		if ((!kind.empty() && entity.kind != kind) ||
			(entity.name != name && (entity.owner.empty() || entity.owner + "::" + entity.name != name))) continue;
		if (selected) throw std::runtime_error("SAGE blueprint: ambiguous declaration selector '" + selector + "'; select a d#ID");
		selected = i;
	}
	if (!selected) throw std::runtime_error("SAGE blueprint: unknown declaration selector: " + selector);
	return *selected;
}

static std::optional<std::vector<std::size_t>> blueprintEntityShortestPath(const SKMBlueprint& graph,
	std::size_t start, std::size_t target) {
	if (start >= graph.declarations.size() || target >= graph.declarations.size())
		throw std::runtime_error("SAGE blueprint: declaration route endpoint is out of range");
	std::vector<std::vector<std::size_t>> outgoing(graph.declarations.size());
	for (std::size_t i = 0; i < graph.relations.size(); ++i) {
		const auto& relation = graph.relations[i];
		if (relation.source >= outgoing.size() || relation.target >= outgoing.size())
			throw std::runtime_error("SAGE blueprint: invalid declaration relation");
		outgoing[relation.source].push_back(i);
	}
	const auto missing = graph.relations.size();
	std::vector<std::size_t> previous(graph.declarations.size(), missing), queue{ start };
	std::vector<bool> visited(graph.declarations.size()); visited[start] = true;
	for (std::size_t pos = 0; pos < queue.size() && !visited[target]; ++pos)
		for (const auto edge : outgoing[queue[pos]]) {
			const auto destination = graph.relations[edge].target;
			if (!visited[destination]) { visited[destination] = true; previous[destination] = edge; queue.push_back(destination); }
		}
	if (!visited[target]) return std::nullopt;
	std::vector<std::size_t> path;
	for (auto node = target; node != start; node = graph.relations[previous[node]].source) path.push_back(previous[node]);
	std::reverse(path.begin(), path.end());
	return path;
}

static std::string blueprintEntityRouteToString(const SKMBlueprint& graph, const std::string& from, const std::string& to) {
	const auto start = blueprintSelectEntity(graph, from), target = blueprintSelectEntity(graph, to);
	const auto path = blueprintEntityShortestPath(graph, start, target);
	std::ostringstream out;
	out << "SAGE POLR: minimum-edge path through resolved declaration relations; not a runtime, authority, isolation, or performance proof\n";
	if (!path) { out << "No path in the known declaration-relation graph from d#" << start + 1 << " to d#" << target + 1 << ".\n"; return out.str(); }
	out << "  d#" << start + 1 << ' ' << graph.declarations[start].kind << ' ' << graph.declarations[start].name << '\n';
	for (const auto edge : *path) {
		const auto& relation = graph.relations[edge];
		const auto& entity = graph.declarations[relation.target];
		out << "    -" << relation.kind << "-> d#" << relation.target + 1 << ' ' << entity.kind << ' ' << entity.name
			<< " [" << relation.evidence << "] at ";
		blueprintLocation(out, relation.location); out << '\n';
	}
	out << "  edges=" << path->size() << '\n';
	return out.str();
}

static std::string blueprintRouteToString(const SKMBlueprint& graph, const std::string& from, const std::string& to) {
	const auto start = blueprintSelect(graph, from), target = blueprintSelect(graph, to);
	const auto path = blueprintShortestPath(graph, start, target);
	std::ostringstream out;
	out << "SAGE POLR: minimum direct resolved call edges; not a runtime reachability or performance proof\n";
	if (!path) {
		out << "No path in the known direct-call graph from #" << start + 1 << " to #" << target + 1
			<< "; indirect/closure calls and other omitted behavior may exist.\n";
		return out.str();
	}
	out << "  #" << start + 1 << ' ' << graph.routines[start].signature << '\n';
	for (const auto index : *path) {
		const auto& edge = graph.calls[index];
		out << "    -> #" << edge.callee + 1 << ' ' << graph.routines[edge.callee].signature << " at ";
		blueprintLocation(out, edge.location); out << '\n';
	}
	out << "  edges=" << path->size() << '\n';
	return out.str();
}
