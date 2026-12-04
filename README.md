# Wombat

<p align="center">
  <img src="assets/wombat-icon-v2.png" alt="Wombat mascot tidying code" width="320">
</p>

<p align="center">
  <a href="https://www.haiku-os.org/"><img alt="Platform: Haiku OS" src="https://img.shields.io/badge/platform-Haiku%20OS-f2c94c"></a>
  <img alt="C++17" src="https://img.shields.io/badge/C%2B%2B-17-00599c?logo=cplusplus&logoColor=white">
  <a href="https://github.com/tree-sitter/tree-sitter"><img alt="Parser: Tree-sitter" src="https://img.shields.io/badge/parser-Tree--sitter-6a5acd"></a>
  <a href="https://github.com/sikosis/wombat/commits/main"><img alt="Last commit" src="https://img.shields.io/github/last-commit/sikosis/wombat"></a>
  <a href="https://github.com/sikosis/wombat/issues"><img alt="Open issues" src="https://img.shields.io/github/issues/sikosis/wombat"></a>
  <img alt="Repository size" src="https://img.shields.io/github/repo-size/sikosis/wombat">
</p>

Wombat is a quick, conservative source-code tidy tool for Haiku. It cleans up
common whitespace problems without trying to rewrite the structure of a file.

## Highlights

- Native Haiku command-line application with no runtime parser dependency.
- Parser-backed Bash formatting with before-and-after syntax validation.
- Colour-coded previews and optional `hum` confirmation.
- Safe check and non-interactive write modes for scripts and automation.
- C++, HTML, Markdown, Bash, POSIX shell, and plain-text cleanup.
- Pinned, reproducible Tree-sitter dependencies.

## Build

Clone Wombat with its parser dependencies, then build it:

```sh
git clone --recurse-submodules https://github.com/sikosis/wombat.git
cd wombat
make
```

The resulting executable is `build/wombat`.

For an existing checkout, initialise the dependencies before building:

```sh
git submodule update --init --recursive
```

`make` also checks for missing dependency content and runs this initialisation
automatically. A recursive clone remains recommended for offline builds.

## Install

Install Wombat into Haiku's non-packaged command directory:

```sh
make install
```

The default destination is `/boot/system/non-packaged/bin/wombat`. `PREFIX`,
`BINDIR`, and `DESTDIR` can be overridden for custom installations or package
staging:

```sh
make install PREFIX=/custom/prefix
make install DESTDIR=/temporary/package-root
```

### Haiku package

On Haiku, build an installable package with:

```sh
make hpkg
```

The package is written to `build/wombat-VERSION-REVISION-ARCHITECTURE.hpkg`.
The revision defaults to `1` and can be overridden when rebuilding the same
Wombat version:

```sh
make hpkg PACKAGE_REVISION=2
```

`make hpkg` checks for `umami` on `PATH` before packaging, then runs
`umami publish` with the full path to the finished package. Set
`UMAMI=/path/to/umami` to use a specific executable. For a local build,
run `make hpkg HPKG_PUBLISH=0`.

## Usage

```sh
# Show the installed version
build/wombat --version

# Preview a tidied file, then confirm whether to apply the changes
build/wombat source.cpp

# Tidy one or more files in place
build/wombat --write source.cpp page.html README.md script.sh

# Keep a copy of the original alongside each changed file
build/wombat --write --backup source.cpp

# Report whether files are clean (exit status 1 when changes are needed)
build/wombat --check source.cpp

# Tidy standard input
cat source.cpp | build/wombat --stdin cpp

# Recursively preview every supported file in a project
build/wombat .
```

Wombat chooses a formatter from the filename extension. Supported file types
are C and C++, HTML, Markdown, and shell scripts. Unknown extensions still get
safe whitespace cleanup. Extensionless files with a Bash or POSIX shell
shebang are recognised as shell scripts.

Directory arguments are traversed recursively in deterministic order. Wombat
skips `.git`, `.hg`, `.svn`, `build`, `node_modules`, `third_party`, and
`vendor` directories, ignores symbolic links, and only selects recognised
source extensions or extensionless shell scripts with a supported shebang.

Wombat saves changes by writing a temporary file beside the original and
renaming it into place. It preserves permission bits and refuses to replace
files with multiple hard links. Pass `--backup` in write mode or during
interactive review to save each changed file's original contents as
`PATH.bak`. If the backup path already exists, Wombat reports an error
and leaves that file and its backup untouched.

Directory walks read `.gitignore` from the requested directory and its
descendants. Rules support wildcards, `**`, directory-only patterns, and
`!` exceptions. An ignored directory is pruned, so an exception cannot
restore files inside it. Explicit file arguments bypass ignore rules.
Wombat skips files containing binary control bytes during directory walks
and rejects such input when passed explicitly by filename or on stdin.

### Project configuration

Add a `.wombatrc` to your project to configure indentation:

```ini
# Indent code with two spaces
indent_style = space
indent_size = 2
```

Wombat searches upward from each input file's directory, or from the current
directory for `--stdin`. The nearest configuration file applies, with
unspecified settings using defaults. The default style is `tab` with a width
of four. Supported sizes are 1 through 16. Blank lines and full-line `#`
comments are allowed. Invalid settings report the config file and line number
before any files are written.

These settings apply to C++, HTML, and shell indentation. For existing C++
and HTML lines, space mode expands leading tabs at the configured tab stops.
For shell blocks, the size sets the number of spaces per level in space mode.

### Bash formatting

Wombat uses the Tree-sitter Bash grammar to parse every Bash and POSIX shell
script before and after formatting. It understands functions, conditionals,
loops, `case`, arrays, arithmetic, command and process substitutions, tests,
redirects, and heredocs. Syntax-sensitive heredoc content is preserved exactly.

Formatting is transactional: if the original script has a syntax error, or if
the formatted result does not parse, Wombat reports the location and refuses
to write the file. It tidies block indentation, pipelines, command separators,
logical operators, trailing whitespace, and line endings while preserving
quoted strings, comments, test expressions, array subscripts, and heredocs.

Optional shell settings in `.wombatrc`:

```ini
bash_case_indent = false
bash_operator_spacing = preserve
bash_redirect_spacing = space
```

- `bash_case_indent` defaults to `true`. Set it to `false` to align case
  patterns with the opening `case` and indent their bodies one level.
- `bash_operator_spacing` defaults to `space` for `|`, `|&`, `&&`, and
  `||`. Set it to `preserve` to keep their existing spacing.
- `bash_redirect_spacing` defaults to `preserve`. Use `space` for
  `2> errors.log` or `compact` for `2>errors.log`. This setting applies to the
  gap after a file redirect. Descriptor closures, heredocs, and process
  substitution targets keep their spacing.

### Markdown formatting

Wombat tidies headings, nested block quotes, ordered and unordered lists, and
aligns pipe tables. It preserves the two trailing spaces used for a Markdown
hard line break while removing accidental trailing whitespace elsewhere.

YAML front matter, fenced code blocks (including Mermaid diagrams), and
indented code blocks are protected from formatting. Inline links, images,
badges, HTML, escaped table pipes, and code spans remain intact.

## Formatting rules

- Unix line endings and exactly one final newline.
- No accidental trailing spaces or tabs; Markdown hard breaks are preserved.
- By default, leading groups of four spaces become tabs in code files.
- C and C++ control statements, operators, commas, semicolons, and opening
  braces use consistent spacing outside strings and comments.
- HTML attributes have consistent spacing around `=`.
- Markdown list markers, nested block quotes, numbered lists, and headings use
  consistent spacing, and pipe tables are aligned by column.
- Shell keywords, pipelines, command lists, and logical operators use
  consistent spacing outside quotes and comments.

Write mode reports `formatted:` or `unchanged:` for every file. Check mode
reports `needs formatting:` or `clean:` so a successful command never looks
like it silently did nothing. With no mode option, Wombat previews the result
as a colour-coded diff: original lines are red, formatted lines are green, and
file headers are cyan. Colour is disabled automatically when output is piped,
when the terminal is unsupported, or when `NO_COLOR` is set. Wombat then asks
whether to apply each changed file independently. For multi-file runs, Wombat
uses `hum pager` to review each diff and `hum confirm` to accept or skip that
file when Hum and an interactive terminal are available. The pager shows line
numbers for the displayed diff rows, making long reviews easier to navigate and
discuss. Otherwise Wombat prints each diff directly and falls back to a built-in
`y/N` prompt per file.

Wombat uses parsing to understand Bash structure, but deliberately avoids
rewriting commands or expressions. This reduces the chance of changing program
behaviour while still providing useful, consistent formatting.

## Roadmap

The dates below show the intended development order rather than fixed release
commitments. Completed work stays in the chart so the project direction is
easy to follow.

```mermaid
gantt
    title Wombat development roadmap
    dateFormat  YYYY-MM-DD
    axisFormat  %b %Y

    section Foundation
    Native CLI and safe file modes       :done, cli, 2026-11-01, 10d
    Tree-sitter Bash integration         :done, parser, after cli, 8d
    Recursive directory support          :done, recursive, 2026-11-19, 1d
    Block-aware Markdown formatting      :done, markdown, 2026-11-20, 1d
    Haiku build validation               :active, haiku, 2026-11-19, 14d

    section Project formatting
    Gitignore and binary-file safety      :done, ignore, 2026-12-04, 1d
    Project configuration file           :done, config, 2026-12-04, 1d
    Bash style options                    :done, styles, 2026-12-04, 1d

    section Distribution
    Atomic writes and backup controls     :done, safety, 2026-12-04, 1d
    Haiku package recipe and metadata     :package, after safety, 21d
    First public release                  :milestone, release, after package, 1d
```

### Planned milestones

| Stage               | Outcome                                                               | Status      |
| ------------------- | --------------------------------------------------------------------- | ----------- |
| Bash foundation     | Parser-backed formatting, heredoc protection, syntax validation       | Complete    |
| Markdown formatting | Protected code blocks, hard breaks, nested quotes, and aligned tables | Complete    |
| Haiku validation    | Native build, install, colours, and `hum` workflow verified           | In progress |
| Project traversal   | Recursive formatting, shebang detection, and safe built-in exclusions | Complete    |
| Ignore rules        | `.gitignore` support and binary-file safety                           | Complete    |
| Configuration       | Project-local `.wombatrc` and configurable indentation                | Complete    |
| Bash style options  | Case, redirect, and operator styles                                   | Complete    |
| Safe writes         | Atomic replacement and optional backups                               | Complete    |
| Distribution        | Haiku package, metadata, and icon                                     | Planned     |
| Release             | Documented, repeatable first public release                           | Planned     |

## Third-party components

Wombat statically builds the MIT-licensed Tree-sitter runtime and official
Tree-sitter Bash grammar from pinned Git submodules. See
[`THIRD_PARTY.md`](THIRD_PARTY.md) for versions and licence links.
