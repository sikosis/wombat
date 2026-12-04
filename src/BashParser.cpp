#include "BashParser.h"

#include <cstring>
#include <sstream>

#include <tree_sitter/api.h>
#include <tree_sitter/tree-sitter-bash.h>

namespace {

void CollectFormatting(TSNode node, const std::string& input, BashParseInfo& parseInfo) {
	const char* type = ts_node_type(node);
	if (std::strcmp(type, "case_item") == 0) {
		parseInfo.casePatterns[ts_node_start_point(node).row] = true;
		parseInfo.caseTerminators[ts_node_end_point(node).row] = true;
	}
	if (std::strcmp(type, "heredoc_body") == 0 || std::strcmp(type, "heredoc_end") == 0) {
		TSPoint start = ts_node_start_point(node);
		TSPoint end = ts_node_end_point(node);
		for (uint32_t row = start.row; row <= end.row && row < parseInfo.protectedLines.size(); ++row) {
			parseInfo.protectedLines[row] = true;
		}
		return;
	}

	uint32_t childCount = ts_node_child_count(node);
	for (uint32_t index = 0; index < childCount; ++index) {
		TSNode child = ts_node_child(node, index);
		const char* token = ts_node_type(child);
		TSPoint start = ts_node_start_point(child);
		TSPoint end = ts_node_end_point(child);
		if (std::strcmp(type, "pipeline") == 0 || std::strcmp(type, "list") == 0) {
			if (std::strcmp(token, "|") == 0 || std::strcmp(token, "|&") == 0
				|| std::strcmp(token, "&&") == 0 || std::strcmp(token, "||") == 0) {
				parseInfo.spacing[start.row].push_back({start.column, end.column, false});
			}
		} else if (std::strcmp(type, "file_redirect") == 0 && !ts_node_is_named(child)) {
			TSNode destination = ts_node_child_by_field_name(node, "destination", 11);
			if (!ts_node_is_null(destination)) {
				TSPoint target = ts_node_start_point(destination);
				uint32_t offset = ts_node_end_byte(child);
				uint32_t targetOffset = ts_node_start_byte(destination);
				// Keep descriptor closures, substitutions and line continuations intact.
				if (end.row == target.row && offset <= targetOffset
					&& input.find_first_not_of(" \t", offset) == targetOffset
					&& std::strchr("<>()", input[targetOffset]) == nullptr
					&& token[std::strlen(token) - 1] != '-') {
					parseInfo.spacing[end.row].push_back({end.column, target.column, true});
				}
			}
		}
		CollectFormatting(child, input, parseInfo);
	}
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool FindParseError(TSNode node, TSNode& errorNode) {
	if (ts_node_is_error(node) || ts_node_is_missing(node)) {
		errorNode = node;
		return true;
	}

	uint32_t childCount = ts_node_child_count(node);
	for (uint32_t index = 0; index < childCount; ++index) {
		if (FindParseError(ts_node_child(node, index), errorNode)) {
			return true;
		}
	}
	return false;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::size_t CountLines(const std::string& input) {
	std::size_t lines = 1;
	for (char character : input) {
		if (character == '\n') {
			++lines;
		}
	}
	return lines;
}
//---------------------------------------------------------------------------------------------------------------------------------//

} // namespace

bool AnalyseBash(const std::string& input, BashParseInfo& parseInfo, std::string& error) {
	TSParser* parser = ts_parser_new();
	if (parser == nullptr) {
		error = "could not create the Bash parser";
		return false;
	}
	if (!ts_parser_set_language(parser, tree_sitter_bash())) {
		ts_parser_delete(parser);
		error = "the Bash grammar is incompatible with the parser runtime";
		return false;
	}

	TSTree* tree = ts_parser_parse_string(parser, nullptr, input.data(), static_cast<uint32_t>(input.size()));
	ts_parser_delete(parser);
	if (tree == nullptr) {
		error = "the Bash parser did not return a syntax tree";
		return false;
	}

	TSNode root = ts_tree_root_node(tree);
	TSNode errorNode;
	if (ts_node_has_error(root) && FindParseError(root, errorNode)) {
		TSPoint point = ts_node_start_point(errorNode);
		std::ostringstream message;
		message << "Bash syntax error at " << point.row + 1 << ':' << point.column + 1;
		error = message.str();
		ts_tree_delete(tree);
		return false;
	}

	std::size_t lines = CountLines(input);
	parseInfo.protectedLines.assign(lines, false);
	parseInfo.casePatterns.assign(lines, false);
	parseInfo.caseTerminators.assign(lines, false);
	parseInfo.spacing.assign(lines, {});
	CollectFormatting(root, input, parseInfo);
	ts_tree_delete(tree);
	return true;
}
//---------------------------------------------------------------------------------------------------------------------------------//
