#include "Formatter.h"

#include "BashParser.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <vector>

namespace {

std::string Lowercase(std::string value) {
	std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) {
		return static_cast<char>(std::tolower(character));
	});
	return value;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string TrimTrailingWhitespace(std::string line) {
	while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) {
		line.pop_back();
	}
	return line;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string FormatIndentation(const std::string& line, const FormatOptions& options) {
	const std::size_t width = std::max<std::size_t>(1, options.indentSize);
	if (!options.useTabs) {
		std::size_t index = 0;
		std::size_t columns = 0;
		while (index < line.size() && (line[index] == ' ' || line[index] == '\t')) {
			columns += line[index] == ' ' ? 1 : width - columns % width;
			++index;
		}
		return std::string(columns, ' ') + line.substr(index);
	}
	std::size_t spaces = 0;
	while (spaces < line.size() && line[spaces] == ' ') {
		++spaces;
	}

	return std::string(spaces / width, '\t') + std::string(spaces % width, ' ') + line.substr(spaces);
}
//---------------------------------------------------------------------------------------------------------------------------------//

void RemoveOutputSpaces(std::string& output) {
	while (!output.empty() && output.back() == ' ') {
		output.pop_back();
	}
}
//---------------------------------------------------------------------------------------------------------------------------------//

void AddOutputSpace(std::string& output) {
	if (!output.empty() && output.back() != ' ' && output.back() != '\t') {
		output.push_back(' ');
	}
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool IsCppOperator(const std::string& line, std::size_t index, std::size_t& length) {
	static const std::vector<std::string> doubleOperators = {
		"==", "!=", "<=", ">=", "+=", "-=", "*=", "/=", "%=", "&&", "||", "<<", ">>"
	};
	for (const std::string& operatorText : doubleOperators) {
		if (line.compare(index, operatorText.size(), operatorText) == 0) {
			length = operatorText.size();
			return true;
		}
	}
	if (line[index] == '=') {
		length = 1;
		return true;
	}
	return false;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string TidyCppLine(std::string line) {
	static const std::vector<std::string> keywords = {"if", "for", "while", "switch", "catch"};
	std::size_t indentationEnd = line.find_first_not_of("\t ");
	if (indentationEnd == std::string::npos) {
		return line;
	}

	for (const std::string& keyword : keywords) {
		const std::string compact = keyword + "(";
		if (line.compare(indentationEnd, compact.size(), compact) == 0) {
			line.insert(indentationEnd + keyword.size(), " ");
		}
	}

	std::string output = line.substr(0, indentationEnd);
	bool singleQuoted = false;
	bool doubleQuoted = false;
	bool escaped = false;
	for (std::size_t index = indentationEnd; index < line.size(); ++index) {
		char character = line[index];
		if (!singleQuoted && !doubleQuoted && character == '/' && index + 1 < line.size() && line[index + 1] == '/') {
			AddOutputSpace(output);
			output += line.substr(index);
			break;
		}
		if (!escaped && character == '\'' && !doubleQuoted) {
			singleQuoted = !singleQuoted;
		} else if (!escaped && character == '"' && !singleQuoted) {
			doubleQuoted = !doubleQuoted;
		}
		if (singleQuoted || doubleQuoted) {
			output.push_back(character);
			escaped = !escaped && character == '\\';
			continue;
		}
		escaped = false;

		std::size_t operatorLength = 0;
		if (IsCppOperator(line, index, operatorLength)) {
			RemoveOutputSpaces(output);
			AddOutputSpace(output);
			output.append(line, index, operatorLength);
			AddOutputSpace(output);
			index += operatorLength - 1;
			while (index + 1 < line.size() && line[index + 1] == ' ') {
				++index;
			}
		} else if (character == ',') {
			RemoveOutputSpaces(output);
			output += ", ";
			while (index + 1 < line.size() && line[index + 1] == ' ') {
				++index;
			}
		} else if (character == ';') {
			RemoveOutputSpaces(output);
			output.push_back(';');
			std::size_t next = line.find_first_not_of(' ', index + 1);
			if (next != std::string::npos && line[next] != ')' && line[next] != '}') {
				output.push_back(' ');
				index = next - 1;
			}
		} else if (character == '{') {
			RemoveOutputSpaces(output);
			if (!output.empty() && output.back() != '(' && output.back() != '[' && output.back() != '{') {
				AddOutputSpace(output);
			}
			output.push_back('{');
		} else {
			output.push_back(character);
		}
	}
	return TrimTrailingWhitespace(output);
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string TidyMarkdownLine(std::string line) {
	std::size_t content = line.find_first_not_of("\t ");
	if (content == std::string::npos) {
		return line;
	}

	if (line[content] == '#') {
		std::size_t headingEnd = line.find_first_not_of('#', content);
		std::size_t headingLevel = headingEnd == std::string::npos ? line.size() - content : headingEnd - content;
		if (headingLevel <= 6 && headingEnd != std::string::npos && line[headingEnd] != ' ') {
			line.insert(headingEnd, " ");
		}
	}

	if (content + 1 < line.size() && (line[content] == '-' || line[content] == '*' || line[content] == '+')
		&& line[content + 1] != ' ') {
		line.insert(content + 1, " ");
	}
	if (line[content] == '>') {
		std::size_t quoteEnd = content;
		std::size_t quoteDepth = 0;
		while (quoteEnd < line.size() && line[quoteEnd] == '>') {
			++quoteDepth;
			++quoteEnd;
			while (quoteEnd < line.size() && line[quoteEnd] == ' ') {
				++quoteEnd;
			}
		}
		std::string quotePrefix;
		for (std::size_t depth = 0; depth < quoteDepth; ++depth) {
			quotePrefix += "> ";
		}
		line = line.substr(0, content) + quotePrefix + line.substr(quoteEnd);
	}
	std::size_t numberEnd = content;
	while (numberEnd < line.size() && std::isdigit(static_cast<unsigned char>(line[numberEnd]))) {
		++numberEnd;
	}
	if (numberEnd > content && numberEnd + 1 < line.size() && line[numberEnd] == '.' && line[numberEnd + 1] != ' ') {
		line.insert(numberEnd + 1, " ");
	}
	return line;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string TrimMarkdownCell(const std::string& value) {
	std::size_t start = value.find_first_not_of(" \t");
	if (start == std::string::npos) {
		return "";
	}
	std::size_t end = value.find_last_not_of(" \t");
	return value.substr(start, end - start + 1);
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string TrimMarkdownTrailingWhitespace(const std::string& line) {
	std::size_t end = line.find_last_not_of(" \t");
	if (end == std::string::npos) {
		return "";
	}
	std::size_t trailingSpaces = line.size() - end - 1;
	if (trailingSpaces >= 2 && line.find('\t', end + 1) == std::string::npos) {
		return line.substr(0, end + 1) + "  ";
	}
	return line.substr(0, end + 1);
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool MarkdownFenceStart(const std::string& line, char& marker, std::size_t& markerLength) {
	std::size_t content = line.find_first_not_of(' ');
	if (content == std::string::npos || content > 3 || (line[content] != '`' && line[content] != '~')) {
		return false;
	}
	marker = line[content];
	markerLength = 0;
	while (content + markerLength < line.size() && line[content + markerLength] == marker) {
		++markerLength;
	}
	return markerLength >= 3;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool MarkdownFenceEnd(const std::string& line, char marker, std::size_t markerLength) {
	char closingMarker = '\0';
	std::size_t closingLength = 0;
	if (!MarkdownFenceStart(line, closingMarker, closingLength) || closingMarker != marker
		|| closingLength < markerLength) {
		return false;
	}
	std::size_t content = line.find_first_not_of(' ');
	return line.find_first_not_of(" \t", content + closingLength) == std::string::npos;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::vector<std::string> SplitMarkdownTableRow(const std::string& line) {
	std::string row = TrimMarkdownCell(line);
	if (!row.empty() && row.front() == '|') {
		row.erase(row.begin());
	}
	if (!row.empty() && row.back() == '|') {
		row.pop_back();
	}

	std::vector<std::string> cells;
	std::string cell;
	bool escaped = false;
	bool code = false;
	for (char character : row) {
		if (character == '`' && !escaped) {
			code = !code;
		}
		if (character == '|' && !escaped && !code) {
			cells.push_back(TrimMarkdownCell(cell));
			cell.clear();
		} else {
			cell.push_back(character);
		}
		escaped = character == '\\' && !escaped;
		if (character != '\\') {
			escaped = false;
		}
	}
	cells.push_back(TrimMarkdownCell(cell));
	return cells;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool MarkdownTableSeparator(const std::vector<std::string>& cells) {
	if (cells.empty()) {
		return false;
	}
	for (std::string cell : cells) {
		if (!cell.empty() && cell.front() == ':') {
			cell.erase(cell.begin());
		}
		if (!cell.empty() && cell.back() == ':') {
			cell.pop_back();
		}
		if (cell.size() < 3 || cell.find_first_not_of('-') != std::string::npos) {
			return false;
		}
	}
	return true;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string RenderMarkdownTableRow(const std::vector<std::string>& cells,
	const std::vector<std::size_t>& widths, bool separator) {
	std::string output = "|";
	for (std::size_t index = 0; index < cells.size(); ++index) {
		std::string cell = cells[index];
		if (separator) {
			bool leftAligned = !cell.empty() && cell.front() == ':';
			bool rightAligned = !cell.empty() && cell.back() == ':';
			std::size_t dashCount = widths[index] - (leftAligned ? 1 : 0) - (rightAligned ? 1 : 0);
			cell = (leftAligned ? ":" : "") + std::string(std::max<std::size_t>(3, dashCount), '-')
				+ (rightAligned ? ":" : "");
		}
		output += " " + cell + std::string(widths[index] - cell.size(), ' ') + " |";
	}
	return output;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string TidyMarkdownText(const std::string& input) {
	std::vector<std::string> lines;
	std::istringstream stream(input);
	std::string line;
	while (std::getline(stream, line)) {
		lines.push_back(line);
	}

	std::vector<bool> protectedLines(lines.size(), false);
	bool frontMatter = !lines.empty() && lines.front() == "---";
	bool fenced = false;
	char fenceMarker = '\0';
	std::size_t fenceLength = 0;
	for (std::size_t index = 0; index < lines.size(); ++index) {
		if (frontMatter) {
			protectedLines[index] = true;
			if (index > 0 && (lines[index] == "---" || lines[index] == "...")) {
				frontMatter = false;
			}
			continue;
		}
		if (fenced) {
			protectedLines[index] = true;
			if (MarkdownFenceEnd(lines[index], fenceMarker, fenceLength)) {
				fenced = false;
			}
			continue;
		}
		if (MarkdownFenceStart(lines[index], fenceMarker, fenceLength)) {
			protectedLines[index] = true;
			fenced = true;
			continue;
		}
		std::size_t content = lines[index].find_first_not_of(' ');
		if (!lines[index].empty() && (lines[index][0] == '\t' || (content != std::string::npos && content >= 4))) {
			protectedLines[index] = true;
		}
	}

	for (std::size_t index = 0; index + 1 < lines.size(); ++index) {
		if (protectedLines[index] || protectedLines[index + 1] || lines[index].find('|') == std::string::npos) {
			continue;
		}
		std::vector<std::string> header = SplitMarkdownTableRow(lines[index]);
		std::vector<std::string> separator = SplitMarkdownTableRow(lines[index + 1]);
		if (header.size() != separator.size() || !MarkdownTableSeparator(separator)) {
			continue;
		}
		std::vector<std::vector<std::string>> rows = {header, separator};
		std::size_t tableEnd = index + 2;
		while (tableEnd < lines.size() && !protectedLines[tableEnd]
			&& lines[tableEnd].find('|') != std::string::npos) {
			std::vector<std::string> cells = SplitMarkdownTableRow(lines[tableEnd]);
			if (cells.size() != header.size()) {
				break;
			}
			rows.push_back(cells);
			++tableEnd;
		}
		std::vector<std::size_t> widths(header.size(), 3);
		for (std::size_t column = 0; column < separator.size(); ++column) {
			std::size_t colons = (!separator[column].empty() && separator[column].front() == ':' ? 1 : 0)
				+ (!separator[column].empty() && separator[column].back() == ':' ? 1 : 0);
			widths[column] = 3 + colons;
		}
		for (std::size_t row = 0; row < rows.size(); ++row) {
			if (row == 1) {
				continue;
			}
			for (std::size_t column = 0; column < rows[row].size(); ++column) {
				widths[column] = std::max(widths[column], rows[row][column].size());
			}
		}
		for (std::size_t row = 0; row < rows.size(); ++row) {
			lines[index + row] = RenderMarkdownTableRow(rows[row], widths, row == 1);
			protectedLines[index + row] = true;
		}
		index = tableEnd - 1;
	}

	std::string output;
	for (std::size_t index = 0; index < lines.size(); ++index) {
		if (!protectedLines[index]) {
			lines[index] = TidyMarkdownLine(TrimMarkdownTrailingWhitespace(lines[index]));
		}
		output += lines[index] + '\n';
	}
	while (output.size() > 1 && output.back() == '\n' && output[output.size() - 2] == '\n') {
		output.pop_back();
	}
	if (output.empty()) {
		output = "\n";
	}
	return output;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string TidyHtmlLine(const std::string& line) {
	std::string output;
	bool singleQuoted = false;
	bool doubleQuoted = false;
	for (std::size_t index = 0; index < line.size(); ++index) {
		char character = line[index];
		if (character == '\'' && !doubleQuoted) {
			singleQuoted = !singleQuoted;
		} else if (character == '"' && !singleQuoted) {
			doubleQuoted = !doubleQuoted;
		}
		if (character == '=' && !singleQuoted && !doubleQuoted) {
			RemoveOutputSpaces(output);
			output.push_back('=');
			while (index + 1 < line.size() && line[index + 1] == ' ') {
				++index;
			}
		} else {
			output.push_back(character);
		}
	}
	return output;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string TidyShellLine(std::string line) {
	static const std::vector<std::string> keywords = {"if", "for", "while", "until", "case"};
	std::size_t content = line.find_first_not_of("\t ");
	if (content == std::string::npos || line[content] == '#') {
		return line;
	}

	for (const std::string& keyword : keywords) {
		if (line.compare(content, keyword.size(), keyword) == 0 && content + keyword.size() < line.size()
			&& line[content + keyword.size()] != ' ' && line[content + keyword.size()] != '\t') {
			line.insert(content + keyword.size(), " ");
		}
	}

	std::string output = line.substr(0, content);
	bool singleQuoted = false;
	bool doubleQuoted = false;
	bool escaped = false;
	bool testExpression = false;
	for (std::size_t index = content; index < line.size(); ++index) {
		char character = line[index];
		if (!singleQuoted && !doubleQuoted && character == '#'
			&& (index == content || std::isspace(static_cast<unsigned char>(line[index - 1])))) {
			AddOutputSpace(output);
			output += line.substr(index);
			break;
		}
		if (!escaped && character == '\'' && !doubleQuoted) {
			singleQuoted = !singleQuoted;
		} else if (!escaped && character == '"' && !singleQuoted) {
			doubleQuoted = !doubleQuoted;
		}
		if (singleQuoted || doubleQuoted) {
			output.push_back(character);
			escaped = !escaped && character == '\\';
			continue;
		}
		escaped = false;

		bool startsDoubleTest = character == '[' && index + 1 < line.size() && line[index + 1] == '[';
		bool startsSingleTest = character == '[' && (index == content
			|| std::isspace(static_cast<unsigned char>(line[index - 1])) || line[index - 1] == ';')
			&& index + 1 < line.size() && std::isspace(static_cast<unsigned char>(line[index + 1]));
		if (startsDoubleTest || startsSingleTest) {
			testExpression = true;
			output.push_back(character);
			if (startsDoubleTest) {
				output.push_back('[');
				++index;
			}
			if (index + 1 < line.size() && line[index + 1] != ' ') {
				output.push_back(' ');
			}
			continue;
		}
		if (character == ']' && testExpression) {
			RemoveOutputSpaces(output);
			AddOutputSpace(output);
			if (index + 1 < line.size() && line[index + 1] == ']') {
				output += "]]";
				++index;
			} else {
				output.push_back(']');
			}
			testExpression = false;
			continue;
		}
		if (testExpression) {
			output.push_back(character);
			continue;
		}

		if (character == ';' && index + 1 < line.size() && (line[index + 1] == ';' || line[index + 1] == '&')) {
			std::size_t length = line.compare(index, 3, ";;&") == 0 ? 3 : 2;
			output.append(line, index, length);
			index += length - 1;
		} else if (character == ';') {
			RemoveOutputSpaces(output);
			output += "; ";
			while (index + 1 < line.size() && line[index + 1] == ' ') {
				++index;
			}
		} else {
			output.push_back(character);
		}
	}
	return TrimTrailingWhitespace(output);
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string ApplyBashSpacing(std::string line, const std::vector<BashSpacing>& spacing,
	const FormatOptions& options) {
	for (auto edit = spacing.rbegin(); edit != spacing.rend(); ++edit) {
		if (edit->redirect) {
			using RedirectSpacing = FormatOptions::RedirectSpacing;
			if (options.bashRedirectSpacing != RedirectSpacing::Preserve) {
				line.replace(edit->start, edit->end - edit->start,
					options.bashRedirectSpacing == RedirectSpacing::Space ? " " : "");
			}
		} else if (options.bashSpaceOperators) {
			std::size_t before = edit->start == 0 ? std::string::npos
				: line.find_last_not_of(" \t", edit->start - 1);
			std::size_t after = line.find_first_not_of(" \t", edit->end);
			if (after != std::string::npos) {
				line.replace(edit->end, after - edit->end, " ");
			}
			if (before != std::string::npos && line[before] != '\\') {
				line.replace(before + 1, edit->start - before - 1, " ");
			}
		}
	}
	return line;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool EndsWith(const std::string& value, const std::string& suffix) {
	return value.size() >= suffix.size()
		&& value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool StartsWith(const std::string& value, const std::string& prefix) {
	return value.compare(0, prefix.size(), prefix) == 0;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool IsShellClosingLine(const std::string& line) {
	return line == "fi" || StartsWith(line, "fi ") || line == "done" || StartsWith(line, "done ")
		|| line == "esac" || StartsWith(line, "esac ") || line == "}"
		|| line == "else" || line.compare(0, 5, "elif ") == 0;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool IsShellOpeningLine(const std::string& line) {
	return line == "else" || line == "do" || line == "then" || EndsWith(line, "; then")
		|| EndsWith(line, "; do") || EndsWith(line, " in") || EndsWith(line, " {");
}
//---------------------------------------------------------------------------------------------------------------------------------//

} // namespace

FileType DetectFileType(const std::string& path) {
	std::size_t dot = path.find_last_of('.');
	std::string extension = dot == std::string::npos ? "" : Lowercase(path.substr(dot + 1));
	if (extension == "c" || extension == "cc" || extension == "cpp" || extension == "cxx"
		|| extension == "h" || extension == "hh" || extension == "hpp") {
		return FileType::Cpp;
	}
	if (extension == "html" || extension == "htm") {
		return FileType::Html;
	}
	if (extension == "md" || extension == "markdown") {
		return FileType::Markdown;
	}
	if (extension == "sh" || extension == "bash") {
		return FileType::Shell;
	}
	return FileType::Plain;
}
//---------------------------------------------------------------------------------------------------------------------------------//

FileType ParseFileType(const std::string& name) {
	std::string type = Lowercase(name);
	if (type == "c" || type == "cpp" || type == "c++") {
		return FileType::Cpp;
	}
	if (type == "html") {
		return FileType::Html;
	}
	if (type == "md" || type == "markdown") {
		return FileType::Markdown;
	}
	if (type == "sh" || type == "shell" || type == "bash") {
		return FileType::Shell;
	}
	return FileType::Plain;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool FormatText(const std::string& input, FileType fileType, std::string& output, std::string& error,
	const FormatOptions& options) {
	std::string normalised;
	normalised.reserve(input.size());
	for (std::size_t index = 0; index < input.size(); ++index) {
		if (input[index] == '\r') {
			if (index + 1 < input.size() && input[index + 1] == '\n') {
				continue;
			}
			normalised.push_back('\n');
		} else {
			normalised.push_back(input[index]);
		}
	}
	if (fileType == FileType::Markdown) {
		output = TidyMarkdownText(normalised);
		return true;
	}

	BashParseInfo bashParseInfo;
	if (fileType == FileType::Shell && !AnalyseBash(normalised, bashParseInfo, error)) {
		return false;
	}

	std::istringstream stream(normalised);
	output.clear();
	std::string line;
	int shellIndentation = 0;
	std::vector<int> caseIndentations;
	std::size_t lineNumber = 0;
	while (std::getline(stream, line)) {
		if (fileType == FileType::Shell && lineNumber < bashParseInfo.protectedLines.size()
			&& bashParseInfo.protectedLines[lineNumber]) {
			output += line + '\n';
			++lineNumber;
			continue;
		}
		if (fileType == FileType::Shell) {
			line = ApplyBashSpacing(line, bashParseInfo.spacing[lineNumber], options);
		}
		line = TrimTrailingWhitespace(line);
		if (fileType != FileType::Plain && fileType != FileType::Markdown) {
			line = FormatIndentation(line, options);
		}
		if (fileType == FileType::Cpp) {
			line = TidyCppLine(line);
		} else if (fileType == FileType::Html) {
			line = TidyHtmlLine(line);
		} else if (fileType == FileType::Shell) {
			line = TidyShellLine(line);
			std::size_t content = line.find_first_not_of("\t ");
			if (content != std::string::npos && line.compare(content, 2, "#!") != 0) {
				std::string shellContent = line.substr(content);
				bool caseTerminator = bashParseInfo.caseTerminators[lineNumber];
				bool caseEnd = shellContent == "esac" || StartsWith(shellContent, "esac ");
				bool casePattern = !caseIndentations.empty() && bashParseInfo.casePatterns[lineNumber];
				if (caseEnd && !caseIndentations.empty()) {
					shellIndentation = caseIndentations.back();
					caseIndentations.pop_back();
				} else if (IsShellClosingLine(shellContent) && shellIndentation > 0) {
					--shellIndentation;
				}
				if (casePattern && !caseEnd) {
					shellIndentation = caseIndentations.back() + 1;
				}
				if (shellIndentation > 0 || IsShellClosingLine(shellContent) || IsShellOpeningLine(shellContent)) {
					std::size_t depth = static_cast<std::size_t>(shellIndentation);
					if (!options.bashIndentCase) {
						for (int caseDepth : caseIndentations) {
							if (shellIndentation > caseDepth) {
								--depth;
							}
						}
					}
					line = (options.useTabs ? std::string(depth, '\t') : std::string(depth * options.indentSize, ' '))
						+ shellContent;
				}
				if (StartsWith(shellContent, "case ") && EndsWith(shellContent, " in")) {
					caseIndentations.push_back(shellIndentation);
				}
				if (IsShellOpeningLine(shellContent)) {
					++shellIndentation;
				}
				if (caseTerminator && !caseEnd && !caseIndentations.empty()) {
					shellIndentation = caseIndentations.back() + 1;
				} else if (casePattern && !caseEnd) {
					shellIndentation = caseIndentations.back() + 2;
				}
			}
		}
		output += line + '\n';
		++lineNumber;
	}

	while (output.size() > 1 && output.back() == '\n' && output[output.size() - 2] == '\n') {
		output.pop_back();
	}
	if (output.empty()) {
		output = "\n";
	}
	if (fileType == FileType::Shell) {
		BashParseInfo formattedParseInfo;
		std::string formattedError;
		if (!AnalyseBash(output, formattedParseInfo, formattedError)) {
			error = "formatter produced invalid Bash: " + formattedError;
			return false;
		}
	}
	return true;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string TidyText(const std::string& input, FileType fileType) {
	std::string output;
	std::string error;
	if (!FormatText(input, fileType, output, error)) {
		return input;
	}
	return output;
}
//---------------------------------------------------------------------------------------------------------------------------------//
