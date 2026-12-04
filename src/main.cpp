#include "Formatter.h"
#include "Version.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <sys/stat.h>
#include <unistd.h>

#if defined(__HAIKU__)
#include <fs_attr.h>
#elif defined(__APPLE__)
#include <copyfile.h>
#endif

namespace {

struct DiffLine {
	char marker;
	std::string text;
};

bool SupportsColour(int descriptor) {
	const char* terminal = std::getenv("TERM");
	return isatty(descriptor) && std::getenv("NO_COLOR") == nullptr
		&& (terminal == nullptr || std::string(terminal) != "dumb");
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string Coloured(const std::string& text, const char* colour, bool enabled) {
	return enabled ? std::string(colour) + text + "\033[0m" : text;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::vector<std::string> SplitLines(const std::string& text) {
	std::vector<std::string> lines;
	std::istringstream stream(text);
	std::string line;
	while (std::getline(stream, line)) {
		lines.push_back(line);
	}
	return lines;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::vector<DiffLine> BuildDiff(const std::string& original, const std::string& formatted) {
	std::vector<std::string> oldLines = SplitLines(original);
	std::vector<std::string> newLines = SplitLines(formatted);
	std::vector<DiffLine> diff;
	if (oldLines.size() * newLines.size() > 2000000) {
		for (const std::string& line : oldLines) {
			diff.push_back({'-', line});
		}
		for (const std::string& line : newLines) {
			diff.push_back({'+', line});
		}
		return diff;
	}

	std::size_t columns = newLines.size() + 1;
	std::vector<unsigned int> lengths((oldLines.size() + 1) * columns, 0);
	for (std::size_t oldIndex = oldLines.size(); oldIndex-- > 0;) {
		for (std::size_t newIndex = newLines.size(); newIndex-- > 0;) {
			std::size_t position = oldIndex * columns + newIndex;
			if (oldLines[oldIndex] == newLines[newIndex]) {
				lengths[position] = lengths[(oldIndex + 1) * columns + newIndex + 1] + 1;
			} else {
				lengths[position] = std::max(lengths[(oldIndex + 1) * columns + newIndex],
					lengths[oldIndex * columns + newIndex + 1]);
			}
		}
	}

	std::size_t oldIndex = 0;
	std::size_t newIndex = 0;
	while (oldIndex < oldLines.size() || newIndex < newLines.size()) {
		if (oldIndex < oldLines.size() && newIndex < newLines.size()
			&& oldLines[oldIndex] == newLines[newIndex]) {
			diff.push_back({' ', oldLines[oldIndex]});
			++oldIndex;
			++newIndex;
		} else if (newIndex >= newLines.size() || (oldIndex < oldLines.size()
			&& lengths[(oldIndex + 1) * columns + newIndex] >= lengths[oldIndex * columns + newIndex + 1])) {
			diff.push_back({'-', oldLines[oldIndex++]});
		} else {
			diff.push_back({'+', newLines[newIndex++]});
		}
	}
	return diff;
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string RenderDiff(const std::string& path, const std::string& original, const std::string& formatted,
	bool colour) {
	std::ostringstream rendered;
	rendered << Coloured("--- " + path + " (original)", "\033[36m", colour) << '\n'
		<< Coloured("+++ " + path + " (formatted)", "\033[36m", colour) << '\n';
	std::vector<DiffLine> diff = BuildDiff(original, formatted);
	std::vector<bool> visible(diff.size(), false);
	for (std::size_t index = 0; index < diff.size(); ++index) {
		if (diff[index].marker == ' ') {
			continue;
		}
		std::size_t start = index > 2 ? index - 2 : 0;
		std::size_t end = std::min(diff.size(), index + 3);
		for (std::size_t context = start; context < end; ++context) {
			visible[context] = true;
		}
	}

	bool previousVisible = false;
	for (std::size_t index = 0; index < diff.size(); ++index) {
		if (!visible[index]) {
			previousVisible = false;
			continue;
		}
		if (!previousVisible && index > 0) {
			rendered << Coloured("@@ ... @@", "\033[36m", colour) << '\n';
		}
		std::string line(1, diff[index].marker);
		line += diff[index].text;
		const char* lineColour = diff[index].marker == '-' ? "\033[31m"
			: (diff[index].marker == '+' ? "\033[32m" : "\033[2m");
		rendered << Coloured(line, lineColour, colour) << '\n';
		previousVisible = true;
	}
	return rendered.str();
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool HasHum() {
	return isatty(STDIN_FILENO) && isatty(STDOUT_FILENO)
		&& std::system("command -v hum >/dev/null 2>&1") == 0;
}
//---------------------------------------------------------------------------------------------------------------------------------//

void ReviewDiff(const std::string& path, const std::string& original, const std::string& formatted,
	bool preferPager) {
	bool colour = SupportsColour(STDOUT_FILENO);
	std::string rendered = RenderDiff(path, original, formatted, colour);
	if (preferPager && HasHum()) {
		FILE* pager = popen("hum pager --show-line-numbers --no-soft-wrap", "w");
		if (pager != nullptr) {
			std::size_t written = std::fwrite(rendered.data(), 1, rendered.size(), pager);
			int result = pclose(pager);
			if (written == rendered.size() && result == 0) {
				return;
			}
		}
	}
	std::cout << rendered;
}
//---------------------------------------------------------------------------------------------------------------------------------//

void PrintStatus(const std::string& label, const std::string& path, const char* colour) {
	std::cout << Coloured(label, colour, SupportsColour(STDOUT_FILENO)) << ' ' << path << '\n';
}
//---------------------------------------------------------------------------------------------------------------------------------//

void PrintUsage() {
	std::cout << "Wombat " << WOMBAT_VERSION << "\n\n"
		<< "Usage: wombat [--write | --check] [--backup] PATH...\n"
		<< "       wombat --stdin TYPE\n\n"
		<< "Options:\n"
		<< "  -w, --write   Tidy files or directories in place and report each result\n"
		<< "  -c, --check   Report whether files or directories are clean\n"
		<< "  --backup      Save the original as PATH.bak before applying changes\n"
		<< "  --stdin TYPE   Tidy standard input as cpp, html, markdown, shell, or plain\n"
		<< "  -v, --version Show the Wombat version\n"
		<< "  -h, --help    Show this help\n";
}
//---------------------------------------------------------------------------------------------------------------------------------//

std::string TrimConfigField(const std::string& field) {
	std::size_t start = field.find_first_not_of(" \t\r");
	return start == std::string::npos ? "" : field.substr(start, field.find_last_not_of(" \t\r") - start + 1);
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool ReadProjectOptions(const std::filesystem::path& path, FormatOptions& options) {
	std::ifstream file(path);
	if (!file) {
		std::cerr << "wombat: cannot read " << path << '\n';
		return false;
	}
	std::string line;
	std::size_t number = 0;
	while (std::getline(file, line)) {
		++number;
		line = TrimConfigField(line);
		if (line.empty() || line.front() == '#') {
			continue;
		}
		std::size_t equals = line.find('=');
		if (equals != std::string::npos) {
			std::string key = TrimConfigField(line.substr(0, equals));
			std::string value = TrimConfigField(line.substr(equals + 1));
			if (key == "indent_style" && (value == "tab" || value == "space")) {
				options.useTabs = value == "tab";
				continue;
			}
			if (key == "bash_case_indent" && (value == "true" || value == "false")) {
				options.bashIndentCase = value == "true";
				continue;
			}
			if (key == "bash_operator_spacing" && (value == "space" || value == "preserve")) {
				options.bashSpaceOperators = value == "space";
				continue;
			}
			if (key == "bash_redirect_spacing") {
				using RedirectSpacing = FormatOptions::RedirectSpacing;
				if (value == "preserve" || value == "space" || value == "compact") {
					options.bashRedirectSpacing = value == "space" ? RedirectSpacing::Space
						: (value == "compact" ? RedirectSpacing::Compact : RedirectSpacing::Preserve);
					continue;
				}
			}
			if (key == "indent_size" && !value.empty() && value.size() <= 2
				&& value.find_first_not_of("0123456789") == std::string::npos) {
				int width = std::stoi(value);
				if (width >= 1 && width <= 16) {
					options.indentSize = static_cast<std::size_t>(width);
					continue;
				}
			}
		}
		std::cerr << "wombat: " << path << ':' << number << ": invalid setting: " << line << '\n';
		return false;
	}
	if (file.bad()) {
		std::cerr << "wombat: failed while reading " << path << '\n';
		return false;
	}
	return true;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool LoadProjectOptions(const std::filesystem::path& start, FormatOptions& options) {
	std::error_code error;
	std::filesystem::path directory = std::filesystem::canonical(start.empty() ? "." : start, error);
	if (error) {
		std::cerr << "wombat: cannot find project configuration from " << start << ": " << error.message() << '\n';
		return false;
	}
	while (true) {
		std::filesystem::path path = directory / ".wombatrc";
		struct stat info;
		if (lstat(path.c_str(), &info) == 0) {
			if (!S_ISREG(info.st_mode)) {
				std::cerr << "wombat: configuration must be a regular file: " << path << '\n';
				return false;
			}
			return ReadProjectOptions(path, options);
		}
		if (errno != ENOENT) {
			std::cerr << "wombat: cannot inspect " << path << ": " << std::strerror(errno) << '\n';
			return false;
		}
		if (directory == directory.root_path()) {
			return true;
		}
		directory = directory.parent_path();
	}
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool ReadFile(const std::string& path, std::string& contents) {
	struct stat fileInfo;
	if (stat(path.c_str(), &fileInfo) != 0) {
		std::cerr << "wombat: cannot inspect '" << path << "': " << std::strerror(errno) << '\n';
		return false;
	}
	if (S_ISDIR(fileInfo.st_mode)) {
		std::cerr << "wombat: '" << path << "' is a directory; recursive formatting is not implemented yet\n";
		return false;
	}
	if (!S_ISREG(fileInfo.st_mode)) {
		std::cerr << "wombat: '" << path << "' is not a regular file\n";
		return false;
	}

	try {
		std::ifstream file(path, std::ios::binary);
		if (!file) {
			std::cerr << "wombat: cannot read '" << path << "'\n";
			return false;
		}
		contents.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		if (file.bad()) {
			std::cerr << "wombat: failed while reading '" << path << "'\n";
			return false;
		}
	} catch (const std::ios_base::failure& exception) {
		std::cerr << "wombat: cannot read '" << path << "': " << exception.what() << '\n';
		return false;
	}
	return true;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool IsSkippedDirectory(const std::string& name) {
	static const std::vector<std::string> skippedDirectories = {
		".git", ".hg", ".svn", "build", "node_modules", "third_party", "vendor"
	};
	return std::find(skippedDirectories.begin(), skippedDirectories.end(), name) != skippedDirectories.end();
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool HasShellShebang(const std::string& path) {
	try {
		std::ifstream file(path, std::ios::binary);
		std::string firstLine;
		if (!file || !std::getline(file, firstLine) || firstLine.compare(0, 2, "#!") != 0) {
			return false;
		}
		return firstLine.find("/bash") != std::string::npos || firstLine.find("/sh") != std::string::npos
			|| firstLine.find(" sh") != std::string::npos || firstLine.find(" bash") != std::string::npos;
	} catch (const std::ios_base::failure&) {
		return false;
	}
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool IsRecursiveCandidate(const std::string& path) {
	return DetectFileType(path) != FileType::Plain || HasShellShebang(path);
}
//---------------------------------------------------------------------------------------------------------------------------------//

struct IgnoreRule {
	std::string directory;
	std::string pattern;
	bool negated;
	bool directoryOnly;
	bool anchored;
};

void LoadIgnoreRules(const std::string& directory, std::vector<IgnoreRule>& rules) {
	std::string path = directory + "/.gitignore";
	struct stat info;
	if (lstat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) {
		return;
	}
	std::ifstream file(path);
	std::string pattern;
	while (std::getline(file, pattern)) {
		if (!pattern.empty() && pattern.back() == '\r') {
			pattern.pop_back();
		}
		while (!pattern.empty() && pattern.back() == ' ') {
			std::size_t position = pattern.size() - 1;
			while (position > 0 && pattern[position - 1] == '\\') {
				--position;
			}
			if ((pattern.size() - 1 - position) % 2 != 0) {
				break;
			}
			pattern.pop_back();
		}
		if (pattern.empty() || pattern.front() == '#' || pattern.find('\0') != std::string::npos) {
			continue;
		}
		bool negated = pattern.front() == '!';
		if (negated) {
			pattern.erase(0, 1);
		}
		bool directoryOnly = !pattern.empty() && pattern.back() == '/';
		if (directoryOnly) {
			pattern.pop_back();
		}
		bool anchored = pattern.find('/') != std::string::npos;
		if (!pattern.empty() && pattern.front() == '/') {
			pattern.erase(0, 1);
		}
		if (!pattern.empty()) {
			rules.push_back({directory, pattern, negated, directoryOnly, anchored});
		}
	}
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool MatchIgnorePath(const std::string& pattern, const std::string& path) {
	if (pattern.find('/') == std::string::npos) {
		return fnmatch(pattern.c_str(), path.c_str(), FNM_PATHNAME) == 0;
	}
	std::vector<std::string> components;
	std::istringstream pathStream(path);
	std::string component;
	while (std::getline(pathStream, component, '/')) {
		components.push_back(component);
	}
	// Each position records how many path components the pattern can consume so far.
	std::vector<bool> matched(components.size() + 1, false);
	matched[0] = true;
	std::istringstream patternStream(pattern);
	while (std::getline(patternStream, component, '/')) {
		if (component == "**") {
			bool trailing = patternStream.eof();
			bool previous = matched[0];
			matched[0] = !trailing && previous;
			for (std::size_t index = 1; index < matched.size(); ++index) {
				bool current = matched[index];
				matched[index] = previous || (!trailing && current) || matched[index - 1];
				previous = current;
			}
		} else {
			for (std::size_t index = components.size(); index > 0; --index) {
				matched[index] = matched[index - 1]
					&& fnmatch(component.c_str(), components[index - 1].c_str(), 0) == 0;
			}
			matched[0] = false;
		}
	}
	return matched.back();
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool IsIgnored(const std::string& path, bool directory, const std::vector<IgnoreRule>& rules) {
	for (auto rule = rules.rbegin(); rule != rules.rend(); ++rule) {
		if (rule->directoryOnly && !directory) {
			continue;
		}
		std::size_t prefix = rule->directory.size() + (rule->directory.back() == '/' ? 0 : 1);
		std::string relative = path.substr(rule->anchored ? prefix : path.find_last_of('/') + 1);
		if (MatchIgnorePath(rule->pattern, relative)) {
			return !rule->negated;
		}
	}
	return false;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool IsBinary(const std::string& contents) {
	return std::any_of(contents.begin(), contents.end(), [](unsigned char character) {
		return character < 32 && character != '\t' && character != '\n' && character != '\r'
			&& character != '\f' && character != '\v';
	});
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool CollectInputPath(const std::string& path, bool fromDirectory, std::vector<std::string>& paths,
	std::vector<IgnoreRule>& rules, std::vector<std::string>& explicitFiles) {
	struct stat fileInfo;
	if (lstat(path.c_str(), &fileInfo) != 0) {
		std::cerr << "wombat: cannot inspect '" << path << "': " << std::strerror(errno) << '\n';
		return false;
	}
	if (S_ISLNK(fileInfo.st_mode)) {
		if (!fromDirectory) {
			std::cerr << "wombat: refusing symbolic link '" << path << "'\n";
			return false;
		}
		return true;
	}
	bool directoryEntry = S_ISDIR(fileInfo.st_mode);
	if (fromDirectory && IsIgnored(path, directoryEntry, rules)) {
		return true;
	}
	if (S_ISREG(fileInfo.st_mode)) {
		if (!fromDirectory || IsRecursiveCandidate(path)) {
			paths.push_back(path);
		}
		if (!fromDirectory) {
			explicitFiles.push_back(path);
		}
		return true;
	}
	if (!S_ISDIR(fileInfo.st_mode)) {
		std::cerr << "wombat: '" << path << "' is not a regular file or directory\n";
		return false;
	}

	DIR* directory = opendir(path.c_str());
	if (directory == nullptr) {
		std::cerr << "wombat: cannot open directory '" << path << "': " << std::strerror(errno) << '\n';
		return false;
	}
	std::vector<std::string> names;
	while (dirent* entry = readdir(directory)) {
		std::string name = entry->d_name;
		if (name != "." && name != ".." && !IsSkippedDirectory(name)) {
			names.push_back(name);
		}
	}
	closedir(directory);
	std::sort(names.begin(), names.end());

	bool success = true;
	std::size_t inheritedRules = rules.size();
	LoadIgnoreRules(path, rules);
	for (const std::string& name : names) {
		std::string child = path.back() == '/' ? path + name : path + "/" + name;
		success = CollectInputPath(child, true, paths, rules, explicitFiles) && success;
	}
	rules.resize(inheritedRules);
	return success;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool CopyFileAttributes(int source, int target) {
#if defined(__HAIKU__)
	DIR* attributes = fs_fopen_attr_dir(source);
	if (attributes == nullptr) {
		return errno == ENOTSUP;
	}
	bool copied = true;
	while (copied) {
		errno = 0;
		dirent* entry = fs_read_attr_dir(attributes);
		if (entry == nullptr) {
			copied = errno == 0;
			break;
		}
		attr_info info;
		if (fs_stat_attr(source, entry->d_name, &info) != 0) {
			copied = false;
			break;
		}
		char buffer[16384];
		off_t offset = 0;
		do {
			std::size_t length = static_cast<std::size_t>(std::min<off_t>(sizeof(buffer), info.size - offset));
			copied = fs_read_attr(source, entry->d_name, info.type, offset, buffer, length)
				== static_cast<ssize_t>(length)
				&& fs_write_attr(target, entry->d_name, info.type, offset, buffer, length)
					== static_cast<ssize_t>(length);
			offset += length;
		} while (copied && offset < info.size);
	}
	fs_close_attr_dir(attributes);
	return copied;
#elif defined(__APPLE__)
	return fcopyfile(source, target, nullptr, COPYFILE_XATTR | COPYFILE_ACL) == 0;
#else
	(void)source;
	(void)target;
	return true;
#endif
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool FinishFile(int target, int source, const struct stat& original, const std::string& contents) {
	bool success = true;
	std::size_t offset = 0;
	while (offset < contents.size()) {
		ssize_t count = write(target, contents.data() + offset,
			std::min<std::size_t>(contents.size() - offset, 65536));
		if (count < 0 && errno == EINTR) {
			continue;
		}
		if (count <= 0) {
			success = false;
			break;
		}
		offset += static_cast<std::size_t>(count);
	}
	struct stat created;
	success = success && fstat(target, &created) == 0;
	if (success && (created.st_uid != original.st_uid || created.st_gid != original.st_gid)) {
		success = fchown(target, original.st_uid, original.st_gid) == 0;
	}
	success = success && CopyFileAttributes(source, target) && fchmod(target, original.st_mode & 0777) == 0
		&& fsync(target) == 0;
	return close(target) == 0 && success;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool MatchesOriginal(int source, const std::string& path, const struct stat& original,
	const std::string& contents) {
	char buffer[16384];
	std::size_t offset = 0;
	while (true) {
		ssize_t count = pread(source, buffer, sizeof(buffer), static_cast<off_t>(offset));
		if (count < 0 && errno == EINTR) {
			continue;
		}
		if (count < 0 || static_cast<std::size_t>(count) > contents.size() - offset
			|| std::memcmp(buffer, contents.data() + offset, static_cast<std::size_t>(count)) != 0) {
			return false;
		}
		if (count == 0) {
			break;
		}
		offset += static_cast<std::size_t>(count);
	}
	struct stat current;
	return offset == contents.size() && lstat(path.c_str(), &current) == 0
		&& current.st_dev == original.st_dev && current.st_ino == original.st_ino
		&& current.st_nlink == 1 && current.st_mode == original.st_mode
		&& current.st_uid == original.st_uid && current.st_gid == original.st_gid;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool WriteFile(const std::string& path, const std::string& originalContents, const std::string& contents,
	bool keepBackup) {
	int source = open(path.c_str(), O_RDWR | O_NOFOLLOW | O_NONBLOCK);
	struct stat original;
	if (source < 0 || fstat(source, &original) != 0 || !S_ISREG(original.st_mode) || original.st_nlink != 1) {
		std::cerr << "wombat: cannot replace '" << path << "': expected a writable regular file with one link\n";
		if (source >= 0) {
			close(source);
		}
		return false;
	}
	std::string temporary = (std::filesystem::path(path).parent_path() / ".wombat-XXXXXX").string();
	int target = mkstemp(temporary.data());
	std::string backup = path + ".bak";
	bool backupCreated = false;
	const char* failure = nullptr;
	if (target < 0) {
		failure = "cannot create a temporary file";
	} else if (!FinishFile(target, source, original, contents)) {
		failure = "cannot finish writing the temporary file";
	} else if (!MatchesOriginal(source, path, original, originalContents)) {
		failure = "file changed since it was read";
	} else if (keepBackup) {
		int backupFile = open(backup.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
		backupCreated = backupFile >= 0;
		if (!backupCreated) {
			std::cerr << "wombat: cannot create backup '" << backup << "': " << std::strerror(errno) << '\n';
			failure = "backup could not be created";
		} else if (!FinishFile(backupFile, source, original, originalContents)) {
			failure = "cannot finish writing the backup";
		} else if (!MatchesOriginal(source, path, original, originalContents)) {
			failure = "file changed while creating the backup";
		}
	}
	if (failure == nullptr && rename(temporary.c_str(), path.c_str()) != 0) {
		failure = "cannot rename the temporary file over the original";
	}
	close(source);
	if (failure != nullptr) {
		if (target >= 0) {
			unlink(temporary.c_str());
		}
		if (backupCreated) {
			unlink(backup.c_str());
		}
		std::cerr << "wombat: '" << path << "': " << failure << '\n';
		return false;
	}
	return true;
}
//---------------------------------------------------------------------------------------------------------------------------------//

FileType FileTypeForContents(const std::string& path, const std::string& contents) {
	FileType fileType = DetectFileType(path);
	if (fileType != FileType::Plain || contents.compare(0, 2, "#!") != 0) {
		return fileType;
	}
	std::size_t firstLineEnd = contents.find('\n');
	std::string shebang = contents.substr(0, firstLineEnd);
	if (shebang.find("/bash") != std::string::npos || shebang.find("/sh") != std::string::npos
		|| shebang.find(" sh") != std::string::npos || shebang.find(" bash") != std::string::npos) {
		return FileType::Shell;
	}
	return fileType;
}
//---------------------------------------------------------------------------------------------------------------------------------//

bool ConfirmChanges() {
	if (HasHum()) {
		return std::system("hum confirm 'Apply changes to this file?'") == 0;
	}

	std::cout << "Apply changes to this file? [y/N] " << std::flush;
	std::string answer;
	if (!std::getline(std::cin, answer)) {
		std::cout << '\n';
		return false;
	}
	return answer == "y" || answer == "Y" || answer == "yes" || answer == "YES" || answer == "Yes";
}
//---------------------------------------------------------------------------------------------------------------------------------//

} // namespace

int main(int argc, char** argv) {
	bool writeFiles = false;
	bool checkFiles = false;
	bool keepBackup = false;
	std::vector<std::string> paths;

	for (int index = 1; index < argc; ++index) {
		std::string argument = argv[index];
		if (argument == "-h" || argument == "--help") {
			PrintUsage();
			return 0;
		}
		if (argument == "-v" || argument == "--version") {
			std::cout << "wombat " << WOMBAT_VERSION << '\n';
			return 0;
		}
		if (argument == "-w" || argument == "--write") {
			writeFiles = true;
		} else if (argument == "-c" || argument == "--check") {
			checkFiles = true;
		} else if (argument == "--backup") {
			keepBackup = true;
		} else if (argument == "--stdin") {
			if (index + 1 >= argc) {
				std::cerr << "wombat: --stdin requires a file type\n";
				return 2;
			}
			FormatOptions options;
			if (!LoadProjectOptions(".", options)) {
				return 2;
			}
			std::string input{std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>()};
			if (IsBinary(input)) {
				std::cerr << "wombat: refusing to format binary standard input\n";
				return 2;
			}
			std::string output;
			std::string error;
			if (!FormatText(input, ParseFileType(argv[++index]), output, error, options)) {
				std::cerr << "wombat: " << error << '\n';
				return 2;
			}
			std::cout << output;
			return 0;
		} else if (!argument.empty() && argument[0] == '-') {
			std::cerr << "wombat: unknown option '" << argument << "'\n";
			return 2;
		} else {
			paths.push_back(argument);
		}
	}

	if (writeFiles && checkFiles) {
		std::cerr << "wombat: --write and --check cannot be used together\n";
		return 2;
	}
	if (paths.empty()) {
		PrintUsage();
		return 2;
	}
	std::vector<std::string> requestedPaths = paths;
	paths.clear();
	std::vector<IgnoreRule> rules;
	std::vector<std::string> explicitFiles;
	bool pathFailed = false;
	for (const std::string& path : requestedPaths) {
		pathFailed = !CollectInputPath(path, false, paths, rules, explicitFiles) || pathFailed;
	}
	std::sort(explicitFiles.begin(), explicitFiles.end());
	std::sort(paths.begin(), paths.end());
	paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
	if (paths.empty()) {
		std::cerr << "wombat: no supported files found\n";
		return 2;
	}

	bool failed = pathFailed;
	bool changed = false;
	std::vector<FormatOptions> projectOptions(paths.size());
	for (std::size_t index = 0; index < paths.size(); ++index) {
		if (!LoadProjectOptions(std::filesystem::path(paths[index]).parent_path(), projectOptions[index])) {
			return 2;
		}
	}
	for (std::size_t index = 0; index < paths.size(); ++index) {
		const std::string& path = paths[index];
		std::string input;
		if (!ReadFile(path, input)) {
			failed = true;
			continue;
		}
		if (IsBinary(input)) {
			if (std::binary_search(explicitFiles.begin(), explicitFiles.end(), path)) {
				std::cerr << "wombat: refusing to format binary file '" << path << "'\n";
				failed = true;
			}
			continue;
		}
		std::string output;
		std::string formattingError;
		if (!FormatText(input, FileTypeForContents(path, input), output, formattingError, projectOptions[index])) {
			std::cerr << "wombat: " << path << ": " << formattingError << '\n';
			failed = true;
			continue;
		}
		if (output == input) {
			if (writeFiles) {
				PrintStatus("unchanged:", path, "\033[33m");
			} else if (checkFiles) {
				PrintStatus("clean:", path, "\033[32m");
			} else {
				PrintStatus("unchanged:", path, "\033[33m");
			}
			continue;
		}
		changed = true;
		if (writeFiles) {
			if (WriteFile(path, input, output, keepBackup)) {
				PrintStatus("formatted:", path, "\033[32m");
			} else {
				failed = true;
			}
		} else if (checkFiles) {
			PrintStatus("needs formatting:", path, "\033[31m");
		} else {
			ReviewDiff(path, input, output, paths.size() > 1);
			if (ConfirmChanges()) {
				if (WriteFile(path, input, output, keepBackup)) {
					PrintStatus("formatted:", path, "\033[32m");
				} else {
					failed = true;
				}
			} else {
				PrintStatus("skipped:", path, "\033[33m");
			}
		}
	}

	return failed ? 2 : (checkFiles && changed ? 1 : 0);
}
//---------------------------------------------------------------------------------------------------------------------------------//
