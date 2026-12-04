#ifndef WOMBAT_FORMATTER_H
#define WOMBAT_FORMATTER_H

#include <string>

enum class FileType {
	Cpp,
	Html,
	Markdown,
	Shell,
	Plain
};

struct FormatOptions {
	bool useTabs = true;
	std::size_t indentSize = 4;
};

FileType DetectFileType(const std::string& path);
FileType ParseFileType(const std::string& name);
bool FormatText(const std::string& input, FileType fileType, std::string& output, std::string& error,
	const FormatOptions& options = {});
std::string TidyText(const std::string& input, FileType fileType);

#endif
