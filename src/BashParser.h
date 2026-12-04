#ifndef WOMBAT_BASH_PARSER_H
#define WOMBAT_BASH_PARSER_H

#include <string>
#include <vector>

struct BashSpacing {
	std::size_t start;
	std::size_t end;
	bool redirect;
};

struct BashParseInfo {
	std::vector<bool> protectedLines;
	std::vector<bool> casePatterns;
	std::vector<bool> caseTerminators;
	std::vector<std::vector<BashSpacing>> spacing;
};

bool AnalyseBash(const std::string& input, BashParseInfo& parseInfo, std::string& error);

#endif
