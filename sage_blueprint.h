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

static SKMBlueprint buildBlueprint(const Program& program, const SemanticAnalysisResult& analysis) {
	std::vector<const Routine*> declarations;
	for (const auto& routine : program.routines) declarations.push_back(&routine);
	std::function<void(const std::vector<Declaration>&)> collect = [&](const auto& items) {
		for (const auto& item : items) std::visit([&](const auto& node) {
			using T = std::decay_t<decltype(node)>;
			if constexpr (std::is_same_v<T, Routine>) declarations.push_back(&node);
			else if constexpr (std::is_same_v<T, ForeignDecl>) declarations.push_back(&node.routine);
			else if constexpr (std::is_same_v<T, ModuleDecl>) collect(node.declarations);
		}, item.node);
	};
	collect(program.declarations);
	std::stable_sort(declarations.begin(), declarations.end(), [](const Routine* a, const Routine* b) {
		return std::tuple(a->specializationOwner, blueprintSignature(*a), a->location.file, a->location.line, a->location.column) <
			std::tuple(b->specializationOwner, blueprintSignature(*b), b->location.file, b->location.line, b->location.column);
	});
	SKMBlueprint graph;
	std::unordered_map<const Routine*, std::size_t> ids;
	for (const auto* routine : declarations) {
		ids.emplace(routine, graph.routines.size());
		graph.routines.push_back({ routine->name, routine->specializationOwner, blueprintSignature(*routine), routine->location, routine->isForeign });
	}
	for (const auto& [call, resolved] : analysis.resolvedRoutineCalls) {
		const auto caller = ids.find(resolved.caller), callee = ids.find(resolved.declaration);
		if (!call || caller == ids.end() || callee == ids.end())
			throw std::runtime_error("SAGE blueprint: resolved call refers to a missing declaration or call site");
		graph.calls.push_back({ caller->second, callee->second, call->location });
	}
	std::sort(graph.calls.begin(), graph.calls.end(), [](const auto& a, const auto& b) {
		return std::tie(a.caller, a.callee, a.location.file, a.location.line, a.location.column) <
			std::tie(b.caller, b.callee, b.location.file, b.location.line, b.location.column);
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
	for (std::size_t i = 0; i < graph.routines.size(); ++i) if (graph.routines[i].name == selector) {
		if (selected) throw std::runtime_error("SAGE blueprint: ambiguous routine name '" + selector + "'; select a #ID from the blueprint");
		selected = i;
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
	for (std::size_t i = 0; i < graph.routines.size(); ++i) {
		const auto& routine = graph.routines[i];
		out << "  #" << i + 1 << ' ' << routine.signature;
		if (!routine.owner.empty()) out << " owner=" << routine.owner;
		if (routine.foreign) out << " [foreign]";
		out << " at "; blueprintLocation(out, routine.location); out << '\n';
	}
	for (const auto& edge : graph.calls) {
		out << "  #" << edge.caller + 1 << " -> #" << edge.callee + 1 << " at ";
		blueprintLocation(out, edge.location); out << '\n';
	}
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
