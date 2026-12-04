#!/bin/sh

set -eu

if [ "${WOMBAT_TEST_TRACE:-0}" = 1 ]; then
	set -x
fi

wombat=${WOMBAT:-build/wombat}
temporary_directory=$(mktemp -d "${TMPDIR:-/tmp}/wombat-test.XXXXXX")
trap 'status=$?
	if [ "$status" -ne 0 ]; then
		printf "Wombat test failed during %s (exit %s). Rerun with WOMBAT_TEST_TRACE=1 make test.\n" "$phase" "$status" >&2
	fi
	rm -rf "$temporary_directory"
	exit "$status"' 0
trap 'exit 1' HUP INT TERM

phase='CLI and package metadata checks'
[ "$("$wombat" --version)" = 'wombat 0.11' ]
"$wombat" --help | grep -q '^Wombat 0\.11$'
"$wombat" --help | grep -q '^  -v, --version Show the Wombat version$'
sh -n scripts/build-hpkg.sh
grep -q '^version       @VERSION@-@REVISION@$' packaging/PackageInfo.in
grep -q '^architecture  @ARCHITECTURE@$' packaging/PackageInfo.in
grep -q '^[[:space:]]*cmd:wombat = @VERSION@$' packaging/PackageInfo.in

phase='basic formatter checks'
printf 'if(true) {  \r\n    return 0;\t\r\n}\r\n\r\n' > "$temporary_directory/sample.cpp"
printf '%s\n' 'void Add() {' "    values.push_back({'-', 1});" '}' > "$temporary_directory/initializer.cpp"
printf '#Heading \n-item\n' > "$temporary_directory/sample.md"
printf '#!/bin/bash\nif [ "$name" != "Wombat" ];then\nprintf "hello"|sed "s/h/H/"&&echo done\nelse\n        echo "a|b" # keep quoted pipe\nfi\n' > "$temporary_directory/sample.sh"
printf '#!/bin/sh\nif [ -n "$value" ];then\necho yes\nfi\n' > "$temporary_directory/extensionless"

write_output=$("$wombat" --write "$temporary_directory/sample.cpp" "$temporary_directory/initializer.cpp" "$temporary_directory/sample.md" "$temporary_directory/sample.sh" "$temporary_directory/extensionless")

expected_cpp='if (true) {
	return 0;
}'
expected_initializer='void Add() {
	values.push_back({'\''-'\'', 1});
}'
expected_markdown='# Heading
- item'
expected_shell='#!/bin/bash
if [ "$name" != "Wombat" ]; then
	printf "hello" | sed "s/h/H/" && echo done
else
	echo "a|b" # keep quoted pipe
fi'
expected_extensionless='#!/bin/sh
if [ -n "$value" ]; then
	echo yes
fi'

[ "$(cat "$temporary_directory/sample.cpp")" = "$expected_cpp" ]
[ "$(cat "$temporary_directory/initializer.cpp")" = "$expected_initializer" ]
[ "$(cat "$temporary_directory/sample.md")" = "$expected_markdown" ]
[ "$(cat "$temporary_directory/sample.sh")" = "$expected_shell" ]
[ "$(cat "$temporary_directory/extensionless")" = "$expected_extensionless" ]
[ "$(printf '%s\n' "$write_output" | grep -c '^formatted: ')" -eq 5 ]
check_output=$("$wombat" --check "$temporary_directory/sample.cpp" "$temporary_directory/initializer.cpp" "$temporary_directory/sample.md" "$temporary_directory/sample.sh" "$temporary_directory/extensionless")
[ "$(printf '%s\n' "$check_output" | grep -c '^clean: ')" -eq 5 ]

printf '%s\n' \
	'---' \
	'title:   Keep exact' \
	'---' \
	'' \
	'#Markdown' \
	'' \
	'Keep this hard break  ' \
	'and trim this one ' \
	'' \
	'>>Nested quote' \
	'1.first item' \
	'' \
	'|Name|Status|' \
	'|:---|---:|' \
	'|Wombat|Ready|' \
	'|Hum|Good|' \
	'' \
	'```bash' \
	'if[ "$name"="Wombat" ];then  ' \
	'echo "#Not a heading"' \
	'fi' \
	'```' > "$temporary_directory/comprehensive.md"
"$wombat" --write "$temporary_directory/comprehensive.md" >/dev/null
[ "$(sed -n '5p' "$temporary_directory/comprehensive.md")" = '# Markdown' ]
[ "$(sed -n '10p' "$temporary_directory/comprehensive.md")" = '> > Nested quote' ]
[ "$(sed -n '11p' "$temporary_directory/comprehensive.md")" = '1. first item' ]
grep -Fq '| Name   | Status |' "$temporary_directory/comprehensive.md"
grep -Fq '| :----- | -----: |' "$temporary_directory/comprehensive.md"
grep -Fq 'if[ "$name"="Wombat" ];then  ' "$temporary_directory/comprehensive.md"
[ "$(sed -n '7p' "$temporary_directory/comprehensive.md")" = 'Keep this hard break  ' ]
[ "$(sed -n '8p' "$temporary_directory/comprehensive.md")" = 'and trim this one' ]
"$wombat" --check "$temporary_directory/comprehensive.md" | grep -q '^clean: '

phase='check and interactive modes'
printf 'if(false) {}  ' > "$temporary_directory/untidy.cpp"
if untidy_output=$("$wombat" --check "$temporary_directory/untidy.cpp"); then
	echo "check mode did not detect an untidy file" >&2
	exit 1
fi
[ "$untidy_output" = "needs formatting: $temporary_directory/untidy.cpp" ]

printf '#!/bin/bash\nif [ -n "$value" ];then\necho yes\nfi\n' > "$temporary_directory/prompt.sh"
decline_output=$(printf 'n\n' | "$wombat" "$temporary_directory/prompt.sh")
[ "$(sed -n '2p' "$temporary_directory/prompt.sh")" = 'if [ -n "$value" ];then' ]
printf '%s\n' "$decline_output" | grep -q "^--- $temporary_directory/prompt.sh (original)$"
printf '%s\n' "$decline_output" | grep -q "^+++ $temporary_directory/prompt.sh (formatted)$"
printf '%s\n' "$decline_output" | grep -q '^-if \[ -n "\$value" \];then$'
printf '%s\n' "$decline_output" | grep -q '^+if \[ -n "\$value" \]; then$'
printf '%s\n' "$decline_output" | grep -q "skipped: $temporary_directory/prompt.sh"

accept_output=$(printf 'y\n' | "$wombat" "$temporary_directory/prompt.sh")
[ "$(sed -n '2p' "$temporary_directory/prompt.sh")" = 'if [ -n "$value" ]; then' ]
printf '%s\n' "$accept_output" | grep -q "formatted: $temporary_directory/prompt.sh"

printf '#!/bin/bash\necho one|cat\n' > "$temporary_directory/confirm-a.sh"
printf '#!/bin/bash\necho two|cat\n' > "$temporary_directory/confirm-b.sh"
multiple_output=$(printf 'y\nn\n' | "$wombat" "$temporary_directory/confirm-a.sh" "$temporary_directory/confirm-b.sh")
[ "$(sed -n '2p' "$temporary_directory/confirm-a.sh")" = 'echo one | cat' ]
[ "$(sed -n '2p' "$temporary_directory/confirm-b.sh")" = 'echo two|cat' ]
printf '%s\n' "$multiple_output" | grep -q "formatted: $temporary_directory/confirm-a.sh"
printf '%s\n' "$multiple_output" | grep -q "skipped: $temporary_directory/confirm-b.sh"

phase='Bash syntax and formatting'
cp tests/fixtures/bash-comprehensive.bash "$temporary_directory/comprehensive.bash"
"$wombat" --write "$temporary_directory/comprehensive.bash" >/dev/null
"$wombat" --check "$temporary_directory/comprehensive.bash" | grep -q '^clean: '
grep -Fq '  Keep these spaces | && ; exactly.' "$temporary_directory/comprehensive.bash"
grep -Fq '    ${this_must_not_expand}' "$temporary_directory/comprehensive.bash"
grep -Fq '[[ $item =~ ^two ]]' "$temporary_directory/comprehensive.bash"
grep -Fq 'done < <(printf' "$temporary_directory/comprehensive.bash"
grep -Fq 'colours=([sky]="blue" [leaf]="green")' "$temporary_directory/comprehensive.bash"
grep -Fq '${colours[sky]}' "$temporary_directory/comprehensive.bash"

printf '#!/bin/bash\nif true; then\necho broken\n' > "$temporary_directory/invalid.bash"
cp "$temporary_directory/invalid.bash" "$temporary_directory/invalid-original.bash"
if "$wombat" --write "$temporary_directory/invalid.bash" >/dev/null 2>&1; then
	echo "invalid Bash was not rejected" >&2
	exit 1
fi
cmp "$temporary_directory/invalid.bash" "$temporary_directory/invalid-original.bash"

phase='directory traversal and binary protection'
mkdir -p "$temporary_directory/directory/nested" "$temporary_directory/directory/build"
printf '#!/bin/bash\nif true;then\necho recursive\nfi\n' > "$temporary_directory/directory/nested/script"
printf '#!/bin/bash\nif true;then\necho ignored\nfi\n' > "$temporary_directory/directory/build/ignored.sh"
printf 'plain text  ' > "$temporary_directory/directory/notes.txt"
"$wombat" --write "$temporary_directory/directory" | grep -q 'formatted: .*nested/script'
[ "$(sed -n '2p' "$temporary_directory/directory/nested/script")" = 'if true; then' ]
[ "$(sed -n '2p' "$temporary_directory/directory/build/ignored.sh")" = 'if true;then' ]
[ "$(cat "$temporary_directory/directory/notes.txt")" = 'plain text  ' ]
"$wombat" --check "$temporary_directory/directory" | grep -q 'clean: .*nested/script'

project="$temporary_directory/ignore-project"
mkdir -p "$project/generated" "$project/sub/deep"
printf '%s\n' '*.cpp' '!keep.cpp' '/root.md' 'generated/' 'sub/**/skip.md' > "$project/.gitignore"
printf '%s\n' '!local.cpp' > "$project/sub/.gitignore"
for path in hidden.cpp keep.cpp root.md generated/keep.cpp sub/root.md sub/local.cpp sub/skip.md sub/deep/skip.md; do
	printf 'untidy \n' > "$project/$path"
done
printf 'text\000binary \n' > "$project/binary.md"
cp "$project/binary.md" "$temporary_directory/binary-original"
"$wombat" --write "$project" >/dev/null
for path in keep.cpp sub/root.md sub/local.cpp; do
	[ "$(cat "$project/$path")" = 'untidy' ]
done
for path in hidden.cpp root.md generated/keep.cpp sub/skip.md sub/deep/skip.md; do
	[ "$(cat "$project/$path")" = 'untidy ' ]
done
"$wombat" --write "$project/hidden.cpp" >/dev/null
[ "$(cat "$project/hidden.cpp")" = 'untidy' ]
binary_status=0
"$wombat" --write "$project/binary.md" >/dev/null 2>"$temporary_directory/binary-error" || binary_status=$?
[ "$binary_status" -eq 2 ]
grep -q 'refusing to format binary file' "$temporary_directory/binary-error"
cmp "$project/binary.md" "$temporary_directory/binary-original"
stdin_status=0
"$wombat" --stdin markdown < "$project/binary.md" >"$temporary_directory/binary-output" 2>/dev/null || stdin_status=$?
[ "$stdin_status" -eq 2 ]
[ ! -s "$temporary_directory/binary-output" ]

phase='project configuration and Bash styles'
config_project="$temporary_directory/config-project"
mkdir -p "$config_project/nested"
printf '%s\r\n' '# project config' 'indent_style = space' 'indent_size = 2' > "$config_project/.wombatrc"
printf '%s\n' 'indent_style = tab' > "$config_project/nested/.wombatrc"
printf 'if true; then\necho one\nfi\n' > "$config_project/sample.sh"
cp "$config_project/sample.sh" "$config_project/nested/sample.sh"
printf '\t<div>text</div>\n' > "$config_project/sample.html"
"$wombat" --write "$config_project" >/dev/null
[ "$(sed -n '2p' "$config_project/sample.sh")" = '  echo one' ]
[ "$(sed -n '2p' "$config_project/nested/sample.sh")" = "$(printf '\techo one')" ]
[ "$(cat "$config_project/sample.html")" = '  <div>text</div>' ]
"$wombat" --check "$config_project" >/dev/null

wombat_absolute="$(cd "$(dirname "$wombat")" && pwd)/$(basename "$wombat")"
stdin_output=$(cd "$config_project" && printf '\t<div>text</div>\n' | "$wombat_absolute" --stdin html)
[ "$stdin_output" = '  <div>text</div>' ]
printf 'if true;then\necho one\nfi\n' > "$config_project/first.sh"
cp "$config_project/first.sh" "$temporary_directory/config-original"
printf '%s\n' 'indent_size = 0' > "$config_project/nested/.wombatrc"
config_status=0
"$wombat" --write "$config_project" >/dev/null 2>"$temporary_directory/config-error" || config_status=$?
[ "$config_status" -eq 2 ]
grep -q '\.wombatrc":1:' "$temporary_directory/config-error"
cmp "$config_project/first.sh" "$temporary_directory/config-original"

styles_project="$temporary_directory/bash-styles"
mkdir -p "$styles_project"
printf '%s\n' 'indent_style = space' 'indent_size = 2' 'bash_case_indent = false' \
	'bash_operator_spacing = preserve' 'bash_redirect_spacing = space' > "$styles_project/.wombatrc"
printf '%s\n' 'case $value in' 'a|b)' 'echo "x|y" 2>errors|&cat&&echo done' ';;&' \
	'c) echo hi >&2 ;;' 'esac' 'cat < <(echo data)' 'cat <<EOF' '2>kept|&untouched' 'EOF' > "$styles_project/sample.sh"
printf '%s\n' 'case $value in' 'a|b)' '  echo "x|y" 2> errors|&cat&&echo done' '  ;;&' \
	'c) echo hi >& 2 ;;' 'esac' 'cat < <(echo data)' 'cat <<EOF' '2>kept|&untouched' 'EOF' > "$temporary_directory/styles-expected"
"$wombat" --write "$styles_project/sample.sh" >/dev/null
cmp "$styles_project/sample.sh" "$temporary_directory/styles-expected"
"$wombat" --check "$styles_project/sample.sh" >/dev/null
printf '%s\n' 'bash_redirect_spacing = compact' > "$styles_project/.wombatrc"
printf '%s\n' 'echo hi 2> errors|&cat||echo failed' 'cat < <(echo data)' 'exec 3>&-' > "$styles_project/sample.sh"
printf '%s\n' 'echo hi 2>errors |& cat || echo failed' 'cat < <(echo data)' 'exec 3>&-' > "$temporary_directory/styles-expected"
"$wombat" --write "$styles_project/sample.sh" >/dev/null
cmp "$styles_project/sample.sh" "$temporary_directory/styles-expected"
"$wombat" --check "$styles_project/sample.sh" >/dev/null

phase='atomic writes and backups'
"$wombat" --help | grep -q '^  --backup '
atomic_file="$temporary_directory/atomic.cpp"
printf 'if(true) {}  \n' > "$atomic_file"
cp "$atomic_file" "$temporary_directory/atomic-original"
chmod 751 "$atomic_file"
"$wombat" --write --backup "$atomic_file" >/dev/null
cmp "$atomic_file.bak" "$temporary_directory/atomic-original"
[ "$(cat "$atomic_file")" = 'if (true) {}' ]
[ "$(find "$atomic_file" "$atomic_file.bak" -perm 751 | wc -l | tr -d ' ')" -eq 2 ]
"$wombat" --write --backup "$atomic_file" >/dev/null
printf 'if(false) {} \n' > "$atomic_file"
cp "$atomic_file" "$temporary_directory/atomic-changed"
backup_status=0
"$wombat" --write --backup "$atomic_file" >/dev/null 2>"$temporary_directory/backup-error" || backup_status=$?
[ "$backup_status" -eq 2 ]
grep -q 'cannot create backup' "$temporary_directory/backup-error"
cmp "$atomic_file" "$temporary_directory/atomic-changed"
cmp "$atomic_file.bak" "$temporary_directory/atomic-original"
[ -z "$(find "$temporary_directory" -name '.wombat-*' -print)" ]

interactive_file="$temporary_directory/interactive.md"
printf '#Heading\n' > "$interactive_file"
printf 'n\n' | "$wombat" --backup "$interactive_file" >/dev/null
[ ! -e "$interactive_file.bak" ]
printf 'y\n' | "$wombat" --backup "$interactive_file" >/dev/null
[ "$(cat "$interactive_file.bak")" = '#Heading' ]
[ "$(cat "$interactive_file")" = '# Heading' ]

printf 'Wombat tests passed.\n'
