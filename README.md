# CCalc

CCalc is a scientific calculator for the Windows console that uses reverse Polish notation (RPN). It is written in C++20 and has no dependencies beyond the standard library and Windows itself.

```
DEG> 100
   1:                    100
DEG> 200+
   1:                    300   100 200 +
DEG> 3/
   1:                    100   300 3 /
```

- Commands run as soon as you finish typing them, usually without pressing Enter
- Input is coloured as you type, and mistakes show in red
- Matching commands are listed as you type, and Tab completes them
- The stack shows which operation gave each value
- Expressions can also be given on the command line, for quick sums and scripts

## Download

Get `CCalc.exe` from the [latest release](https://github.com/DTBob/CCalc/releases/latest) and run it. There is nothing to install. It needs 64-bit Windows 10 or later.

Windows may show a warning the first time you run it. To build it yourself instead, see [Building](#building).

## How RPN works

You enter the numbers first and the operation after them. Numbers wait on a stack, and each command takes what it needs from the top and puts its result back. There are no brackets and no rules about which operation goes first.

To work out (3 + 4) × 5:

```
DEG> 3
   1:                      3
DEG> 4+
   1:                      7   3 4 +
DEG> 5*
   1:                     35   7 5 *
```

Level 1 is the top of the stack, the last value entered. In the command list below, *x* is level 1 and *y* is level 2, so `10 4 -` gives 6.

## Using it interactively

Run `CCalc` with no arguments. The prompt shows the angle mode, `DEG>` or `RAD>`. It starts in degrees.

### Typing numbers and commands

Type a number and press Enter to put it on the stack. You can also put several numbers and commands on one line.

Spaces are only needed between two numbers, and between a name and a number or name after it: `30sin`, `2 3 4*+` and `9 sqrt 2*` all work. Upper and lower case are the same. Numbers can have an exponent, as in `2.5e-3`.

### When a command runs

A command runs as soon as more typing could not change its meaning. `200+` adds the moment you press `+`, and `16sqrt` runs on the `t`. These wait for Space or Enter:

- a name that could become a longer one, such as `sin`, which could be `sinh`
- a `-` at the start of a line or after a space, which could be the start of `-5`
- `2e-` and `2e+`, which could be the start of an exponent

These wait for Enter:

- numbers with no command after them
- a line with a mistake in it, and anything typed in the middle of a line
- `quit` and `exit`

Pressing Enter on an empty line copies level 1. The first Enter after a command that ran by itself is ignored, so pressing it out of habit does no harm.

### Colours

| Colour | Meaning |
| --- | --- |
| Cyan | number |
| Magenta | operator, such as `+` |
| Yellow | function, such as `sin` |
| Green | constant, such as `pi` |
| Red | not valid |

A name that is not complete yet stays in the normal colour.

### Keys

| Key | What it does |
| --- | --- |
| Tab, Shift+Tab | fill in the next or previous command in the list; with nothing to complete, Tab types a space |
| Esc | after Tab, go back to what you typed; otherwise clear the line |
| Up, Down | go through earlier lines |
| Left, Right, Home, End | move within the line |
| Ctrl+Left, Ctrl+Right | move by a word |
| Backspace, Delete | delete a character |
| Ctrl+C | leave the calculator |

### The stack

The stack is shown after every line, with level 1 at the bottom. Only the top 10 levels are shown, but there is no limit on how many it holds.

Beside each value is the operation that gave it. Numbers you typed have nothing beside them. The note stays with its value when you use `swap`, `roll`, `dup` or `undo`.

### Mistakes

If a line has a mistake in it, none of it runs. If a command cannot give a result, the line stops there and the command's values stay on the stack:

```
DEG> 5 0/
  Error: /: division by zero
   2:                      5
   1:                      0
```

`undo` puts the stack back as it was before the last line. A command that ran by itself counts as a line. Only one step is remembered, so a second `undo` brings the change back.

## Using it from the command line

Give CCalc an expression and it prints the result and exits:

```
> CCalc 100 200 +
300
> CCalc 3 sq 4 sq + sqrt
5
> CCalc 1000 1.05 10 pow *
1628.89462677744
> CCalc rad pi 2 / sin
1
```

If several values are left on the stack, each is printed on its own line with level 1 last. Errors go to standard error and the exit code is 1; otherwise it is 0. `CCalc --help` prints the list of commands.

Some shells give special meaning to characters that CCalc uses. Put the expression in quotes, as in `CCalc "2 10^"`, if it contains `^` in cmd, or `*` or `/` in Git Bash. PowerShell needs no quotes for any of the operators.

Input can also be redirected from a file or another program. Each line then runs as if you had pressed Enter after it, without colours or completion.

## Commands

### Arithmetic

| Command | Result |
| --- | --- |
| `+` | y + x |
| `-` | y - x |
| `*` | y × x |
| `/` | y ÷ x |
| `%` | x percent of y |
| `mod` | remainder of y ÷ x, with the sign of x |
| `chs`, `neg` | x with its sign changed |
| `inv` | 1 ÷ x |
| `abs` | absolute value of x |
| `!`, `fact` | factorial of x; also works for fractions, using the gamma function |

### Powers and logs

| Command | Result |
| --- | --- |
| `^`, `pow` | y to the power x |
| `root` | x-th root of y |
| `sq` | x squared |
| `sqrt` | square root |
| `cbrt` | cube root |
| `exp` | e to the power x |
| `alog` | 10 to the power x |
| `ln` | natural log |
| `log`, `log10` | log base 10 |
| `log2` | log base 2 |

### Trigonometry

| Command | Result |
| --- | --- |
| `sin`, `cos`, `tan` | sine, cosine and tangent of an angle |
| `asin`, `acos`, `atan` | the angle with that sine, cosine or tangent |
| `sinh`, `cosh`, `tanh` | hyperbolic sine, cosine and tangent |
| `asinh`, `acosh`, `atanh` | their inverses |

### Angles

| Command | Result |
| --- | --- |
| `deg` | work in degrees |
| `rad` | work in radians |
| `todeg` | x converted from radians to degrees |
| `torad` | x converted from degrees to radians |

### Rounding

| Command | Result |
| --- | --- |
| `round` | nearest whole number; halves round away from zero |
| `floor` | rounded down |
| `ceil` | rounded up |
| `int` | whole part |
| `frac` | fractional part |

### Constants

| Command | Result |
| --- | --- |
| `pi` | 3.14159265358979 |
| `e` | 2.71828182845905 |

### Stack

| Command | What it does |
| --- | --- |
| `dup` | copy level 1 |
| `drop` | remove level 1 |
| `swap` | exchange levels 1 and 2 |
| `roll` | move level 1 to the far end of the stack |
| `clear`, `clr` | empty the stack |
| `undo` | undo the last line |

### Other

These only work alone on a line.

| Command | What it does |
| --- | --- |
| `help`, `?` | list the commands |
| `quit`, `exit` | leave the calculator |

## Precision

Values are 64-bit floating-point numbers, shown to 15 significant digits. The largest is about 1.8e308, so factorials work up to `170!`. In degrees, whole quarter turns are exact: `180 sin` is 0, and `90 tan` is an error, not a very large number.

## Building

You need Visual Studio 2026 with the "Desktop development with C++" workload. Open `CCalc.slnx` and build, or run this in a Developer PowerShell:

```powershell
msbuild CCalc.slnx /p:Configuration=Release /p:Platform=x64
```

The program is then `x64\Release\CCalc.exe`. For a 32-bit build use `/p:Platform=x86`, which puts it in `Release\CCalc.exe`.

Release builds include the Visual C++ runtime, so `CCalc.exe` can be copied to another PC and run there by itself.

The x64 Release build also signs the program when the author's signing script is on the PC. Anywhere else it skips that step, and the program works the same without a signature.

## The source

| File | Contents |
| --- | --- |
| `Calculator.h`, `Calculator.cpp` | the calculator: the stack, the command table and the rules for reading a line |
| `LineEditor.h`, `LineEditor.cpp` | console input: keys, colours, completion and history |
| `main.cpp` | connects the two, prints the stack and help, and handles command-line arguments |
| `CCalc.rc`, `CCalc.ico` | the program's icon |

To add a function, add a line to the table in `Calculator::commands()`. Help, colouring and completion pick it up from there:

```cpp
{ "Arithmetic", "half", "", "x / 2", [](double x) { return x / 2.0; } },
```

The fields are the group, the name, another name if there is one, the help text and the function. A function of two values takes `(double y, double x)`.

## Licence

CCalc is released under the MIT License. See [LICENSE.txt](LICENSE.txt).
