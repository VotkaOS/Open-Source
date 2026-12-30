# Scripts in VotkaOS

VotkaOS runs three kinds of scripts:

| File | Language | Start it with |
|---|---|---|
| `.vk` | VotkaOS's own language | `run a.vk` or `./a.vk` or `a.vk` |
| `.sh` | Linux-style shell script | `run a.sh` or `sh a.sh` or `./a.sh` |
| `.bat` `.cmd` | Windows batch file | `run a.bat` or `bat a.bat` or `./a.bat` |

- Words after the file name are the arguments: `run a.sh one "two words"`.
- `Ctrl+C` stops a script.
- A script in `/bin` is a command: `/bin/hey.vk` runs when you type `hey`.
- A first line like `#!/bin/sh` or `#!/bin/vk` picks the language when the file has another name.
- Write scripts with `nano FILE`. Three samples are in `~/examples` on a new installation.

## The `.vk` language

```vk
# a comment
let name = "Beny"               // a new variable
let n = 3
n += 1                          // = += -= *= /= %=
say "Hello {name}, {n * 2}"     // { } inside "..." is computed
say 'plain {text}', n           // '...' is taken as it is; a comma adds a space
print "no new line"; say

if n > 3 and name != "" { say "yes" }
else if n == 3 { say "three" }
else { say "no" }

while n > 0 { n -= 1 }
repeat 3 { print "*" }
for i in 1..10 by 3 { print " {i}" }
say
for line in "first\nsecond" { say "- {line}" }

fn add(a, b) {
    return a + b
}
say add(2, 3)

$ echo a shell command > /tmp/t.txt
say read("/tmp/t.txt")
say run("ls /") + "."
```

| Statement | Meaning |
|---|---|
| `say A, B` / `print A` | write text, with / without a new line at the end |
| `ask NAME "question"` | read a line from the keyboard; `42` becomes a number |
| `if` `else if` `else` | conditions: `== != < <= > >= and or not` |
| `while C { }` `loop { }` `repeat N { }` | loops, with `break` and `continue` |
| `for i in A..B by STEP { }` | count; without `by` the step is 1 |
| `for x in TEXT { }` | every line of a text |
| `fn NAME(a, b) { }` `return V` | functions; `let` inside them is local |
| `$ COMMAND` | a shell command with pipes and `>`; its result is in `status` (0 = fine) |
| `color red` `color white on blue` `color` | text color; alone: back to normal |
| `at COLUMN, ROW` `clear` | move the cursor (from 0), clear the screen |
| `sleep SECONDS` `wait MILLISECONDS` `pause` | wait |
| `exit N` | end the script |

`{value}` in a `$` line is always plain text, so a name like `a; rm b` cannot start a second command.

| Functions | |
|---|---|
| Text | `len(s)` `upper(s)` `lower(s)` `trim(s)` `sub(s, from, length)` `find(s, part)` (-1 = none) `word(s, number)` `replace(s, old, new)` `chr(n)` `ord(s)` |
| Numbers | `int(s)` `str(n)` `abs(n)` `min(a, b)` `max(a, b)` `rand(from, to)` |
| Keyboard | `key()` the key that waits or `""`, `waitkey()`; names: `up down left right enter esc space backspace tab` or the character |
| Files | `read(f)` `write(f, s)` `append(f, s)` `exists(f)` `isdir(f)` |
| System | `run("command")` its output, `args()` `arg(n)`, `time()` seconds since midnight, `ms()`; ready variables: `user` `hostname` `home` `pwd` `status` |

Numbers are 32-bit integers. `+` joins texts, `"-" * 20` repeats one.

A small game:

```vk
let secret = rand(1, 100)
let tries = 0
loop {
    ask g "Guess (1-100, empty = stop): "
    if g == "" { break }
    tries += 1
    if g < secret { say "Higher" }
    else if g > secret { say "Lower" }
    else { color yellow; say "Yes! {tries} tries"; break }
}
```

## `.sh`

```sh
#!/bin/sh
name=${1:-$USER}
count() { echo "$# arguments"; }
count a b c
for f in *.txt; do
    if [ -f "$f" ]; then echo "$f: $(wc -l < "$f") lines"; fi
done
i=0
while [ $i -lt 3 ]; do i=$((i + 1)); done
case "$name" in a*) echo A ;; *) echo "$name" ;; esac
printf 'b\na\n' | sort | while read x; do echo "- $x"; done
cat <<END
Hello $name
END
```

Works: variables, quotes, `$1 $# $@ $?`, `${x:-y} ${x:=y} ${x:+y} ${#x} ${x%y} ${x%%y} ${x#y} ${x##y}`, `$(...)`, `$((...))`, `if while until for case`,
`for ((;;))`, functions, `local export unset shift eval source read set -e`, `test [ [[`, `&& || !`, pipes, `< > >> 2>/dev/null 2>&1`, `<<END`, `* ? [a-z]` in file names.

Not there: background jobs (`&` runs normally), `trap`, arrays, `{a,b}`, `getopts`, `awk`, `sed`. A `( )` group keeps its folder and `exit` to itself, but not its variables.

## `.bat`

```bat
@echo off
set name=%1
if "%name%"=="" set name=%USERNAME%
echo Hello %name%
for /l %%i in (1,1,3) do (
    set /a n=%%i*2
    echo %%i %n%
)
call :sub one
goto :eof
:sub
echo sub %1
exit /b 0
```

Works: `set`, `set /a`, `set /p`, `if [not] exist defined errorlevel == equ neq lss leq gtr geq` with `else`, `for`, `for /l`, `for /f` (`delims=`, `tokens=*`, `tokens=1`),
`goto`, `call`, `shift`, `exit /b`, `pause`, `timeout`, `color 0A`, `%1 %* %~dp0 %~nx1 %x:~0,3% %x:a=b%`, `& && ||`, pipes and `>nul 2>nul`.
`dir copy move del ren md rd type cls find findstr ver` are turned into the VotkaOS commands and `\` in paths becomes `/`.

One thing differs from Windows on purpose: `%x%` inside a `( )` block has its current value, so counters work without `!x!` (which works too, after `setlocal enabledelayedexpansion`).

## Limits

A file is at most 4 KB, a text 8 KB, a script has up to 128 variables and calls go 40 levels deep. A command takes up to 30 arguments. Scripts need a machine with 8 MB of memory.
