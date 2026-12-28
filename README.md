# CCalc

CCalc is a scientific calculator for the Windows console that uses reverse Polish notation (RPN). It is written in C++20 and has no dependencies beyond the standard library and Windows itself. Many of its features come from the [HP-15C](https://en.wikipedia.org/wiki/HP-15C), a classic programmable scientific calculator.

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
- Numbers can be shown with fixed decimals, or in scientific or engineering notation
- There are registers to keep values in, statistics with line fitting, and small programs
- It can solve equations and work out integrals
- Registers and programs are still there the next time you start it
- Expressions can also be given on the command line, for quick sums and scripts

## Download

Get `CCalc.exe` from the [latest release](https://github.com/DTBob/CCalc/releases/latest) and run it. There is nothing to install, and the only file it creates is the one that [keeps your registers and programs](#between-sessions). It needs 64-bit Windows 10 or later.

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

Run `CCalc` with no arguments. The prompt shows the angle mode: `DEG>`, `RAD>` or `GRAD>`. It starts in degrees.

### Typing numbers and commands

Type a number and press Enter to put it on the stack. You can also put several numbers and commands on one line.

Spaces are only needed between two numbers, and between a name and a number or name after it: `30sin`, `2 3 4*+` and `9 sqrt 2*` all work. Upper and lower case are the same. Numbers can have an exponent, as in `2.5e-3`.

### When a command runs

A command runs as soon as more typing could not change its meaning. `200+` adds the moment you press `+`, and `16sqrt` runs on the `t`. These wait for Space or Enter:

- a name that could become a longer one, such as `sin`, which could be `sinh`
- a `-` at the start of a line or after a space, which could be the start of `-5`
- `2e-` and `2e+`, which could be the start of an exponent

Some commands need one more character, such as the 2 in `fix 2` or the a in `sto a`. They run as soon as you type it, and the space before it can be left out if it is a digit: `fix2`.

These wait for Enter:

- numbers with no command after them
- a line with a mistake in it, and anything typed in the middle of a line
- `quit` and `exit`
- a [program](#programs), unless you end it with `rtn`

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

`undo` puts the stack back as it was before the last line, and also the registers and the statistics. A command that ran by itself counts as a line. Only one step is remembered, so a second `undo` brings the change back.

## Showing numbers

Numbers normally show as many digits as they need, up to 15. These commands change that until you choose another:

| Command | 12345.678 is shown as |
| --- | --- |
| `fix 2` | `12345.68` |
| `sci 2` | `1.23e+04` |
| `eng 2` | `12.3e+03` |
| `std` | `12345.678` |

The digit, 0 to 9, is how many decimal places to show. For `eng` it is how many digits follow the first one, and the exponent is always a multiple of 3, to match prefixes such as kilo and micro.

Only the display changes. The full value is kept, and the note beside it always shows the full numbers. Use `rnd` to round the value itself to what is shown.

```
DEG> fix 2
  (empty)
DEG> 2 3 /
   1:                   0.67   2 3 /
DEG> rnd
   1:                   0.67   0.666666666666667 rnd
DEG> std
   1:                   0.67   0.666666666666667 rnd
```

`fix` changes to an exponent for numbers that are too large to show in full, or so small that only zeros would be left. Halves round away from zero, so 1.005 with `fix 2` is 1.01.

## Registers

There are 36 registers for keeping values in, named `0` to `9` and `a` to `z`. `sto` stores level 1 and leaves it on the stack, and `rcl` brings a value back:

```
DEG> 1.1 sto t
   1:                    1.1
DEG> 250 rcl t *
   2:                    1.1
   1:                    275   250 1.1 *
```

`sto+`, `sto-`, `sto*` and `sto/` change the value in a register without recalling it. `5 sto+ a` adds 5 to register a. `mem` lists everything that is stored.

`last` recalls level 1 as it was just before the last calculation, which helps when you have used the wrong operation or need the same number again.

## Statistics

Add each pair of values with `sum+`, with y first and then x. Then ask for the averages, the standard deviations or the straight line that fits best:

```
DEG> 2 1 sum+ 4 2 sum+ 5 3 sum+ 4 4 sum+ 5 5 sum+
  5 data points
  (empty)
DEG> mean
   2:                      4   mean (y)
   1:                      3   mean (x)
DEG> clear linreg
   2:                    0.6   linreg (slope)
   1:                    2.2   linreg (intercept)
DEG> clear 6 est
   1:                    5.8   6 est
```

For single values, use `sumx+` instead. To take out a mistake, enter the same values again with `sum-` or `sumx-`. `sumclear` removes all the data.

## Programs

A program is a series of steps with a name, which is one digit or letter. `lbl` starts it and `rtn` ends it. It is stored, not run. `gsb` then runs it on whatever is on the stack:

```
DEG> lbl c 32 - 5 * 9 / rtn
  (empty)
DEG> 212 gsb c
   1:                    100   212 gsb c
```

Steps can be numbers and any commands except `undo` and `lbl`, including `sto`, `rcl` and `gsb` for other programs. To change a program, press Up to get its line back, edit it and press Enter. `lbl c rtn`, with no steps, removes it.

### Solving equations

`solve` finds a value for which a program gives 0. This program is x² - 2, so the answer is the square root of 2:

```
DEG> lbl a sq 2 - rtn
  (empty)
DEG> 1 2 solve a
   1:        1.4142135623731   1 2 solve a
```

The two numbers before it are guesses. The answer is usually near them but need not be between them, and other guesses may lead to other answers.

The program finds x on several levels of the stack, so it can use it more than once. For x² - 3x - 10, written as (x - 3)x - 10, the steps are `3 - * 10 -`.

### Integrals

`area` works out the integral of a program between two limits:

```
DEG> lbl b sq rtn
  (empty)
DEG> 0 3 area b
   1:                      9   0 3 area b
```

The program can be undefined at the limits themselves, as 1/√x is at 0. The answer is shown only to the digits that can be trusted, and if that is fewer than about six you get an error instead.

Use `rad` for integrals of `sin`, `cos` and so on. In degrees, the answers are not the ones in textbooks.

## Between sessions

CCalc saves the registers and programs whenever they change, and brings them back the next time you start it. You can close the window at any time without losing them. The stack, the statistics, and the angle and display settings start afresh.

They are in a small text file, `%LOCALAPPDATA%\CCalc\memory.txt`. Nothing in it leaves your PC. To forget everything, close CCalc and delete the file. To keep the file somewhere else, set the environment variable `CCALC_MEMORY` to its full path.

If you have two windows open, each one saves only what you change in it. A window does not see what the other has saved until you start it again.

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
> CCalc fix 2 1000 1.05 10 pow *
1628.89
> CCalc lbl a sq 2 - rtn 1 2 solve a
1.4142135623731
```

If several values are left on the stack, each is printed on its own line with level 1 last. Errors go to standard error and the exit code is 1; otherwise it is 0. `CCalc --help` prints the list of commands.

Some shells give special meaning to characters that CCalc uses. Put the expression in quotes, as in `CCalc "2 10^"`, if it contains `^` in cmd, or `*` or `/` in Git Bash. PowerShell needs no quotes for any of the operators.

Input can also be redirected from a file or another program. Each line then runs as if you had pressed Enter after it, without colours or completion.

Both ways can use the registers and programs that you have saved, so `CCalc 212 gsb c` works if you have stored a program c. They never change what is saved: a register or program set there is gone when CCalc exits.

## Commands

Where a name is followed by *n*, type a digit. For *r* (a register) and *p* (a program), type a digit or a letter.

### Arithmetic

| Command | Result |
| --- | --- |
| `+` | y + x |
| `-` | y - x |
| `*` | y × x |
| `/` | y ÷ x |
| `%` | x percent of y |
| `delta%`, `d%` | percent change from y to x |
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

### Angles and time

| Command | Result |
| --- | --- |
| `deg` | work in degrees |
| `rad` | work in radians |
| `grad` | work in gradians, 400 to a full turn |
| `todeg` | x converted from radians to degrees |
| `torad` | x converted from degrees to radians |
| `topolar` | the point x, y as a radius (level 1) and an angle (level 2) |
| `torect` | radius x and angle y as the point x (level 1), y (level 2) |
| `tohms` | hours as h.mmss, so 1.5 becomes 1.3, meaning 1 hour 30 minutes; also works for degrees |
| `fromhms` | h.mmss as hours |

### Rounding

| Command | Result |
| --- | --- |
| `round` | nearest whole number; halves round away from zero |
| `floor` | rounded down |
| `ceil` | rounded up |
| `int` | whole part |
| `frac` | fractional part |
| `rnd` | rounded to what is shown |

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
| `last`, `lstx` | level 1 before the last calculation |
| `roll` | move level 1 to the far end of the stack |
| `unroll` | bring the value at the far end to level 1 |
| `clear`, `clr` | empty the stack |
| `undo` | undo the last line |

### Display

| Command | What it does |
| --- | --- |
| `fix n` | show *n* decimal places |
| `sci n` | scientific notation with *n* decimal places |
| `eng n` | engineering notation with *n* digits after the first |
| `std`, `all` | show as many digits as needed |

### Registers

| Command | What it does |
| --- | --- |
| `sto r` | store x |
| `rcl r` | recall the value |
| `sto+ r`, `sto- r` | add x to the register, or subtract it |
| `sto* r`, `sto/ r` | multiply the register by x, or divide it |
| `regclear` | set all the registers to 0 |

### Statistics

With pairs of values, `mean` and `sdev` give the answer for x on level 1 and for y on level 2.

| Command | Result |
| --- | --- |
| `sum+`, `sum-` | add or remove the pair y, x |
| `sumx+`, `sumx-` | add or remove x alone |
| `mean` | averages |
| `sdev` | sample standard deviations, which divide by n - 1 |
| `linreg`, `lr` | the best straight line: its slope (level 2) and its value at x = 0 (level 1) |
| `est` | y on that line for this x |
| `corr` | how well the line fits, from -1 to 1 |
| `sumclear` | remove all the data |

### Probability

| Command | Result |
| --- | --- |
| `comb` | how many ways there are to pick x things out of y |
| `perm` | the same when the order matters |
| `rand` | a random number from 0 up to, but not including, 1 |
| `seed` | restart `rand` from x, to get the same numbers again |

### Programs

| Command | What it does |
| --- | --- |
| `lbl p` | start a program |
| `rtn` | end it |
| `gsb p`, `run p` | run it |
| `solve p` | find where it gives 0, starting from the guesses y and x |
| `area p` | its integral from y to x |

### Other

These only work alone on a line.

| Command | What it does |
| --- | --- |
| `mem` | show the registers, statistics and programs |
| `help`, `?` | list the commands |
| `quit`, `exit` | leave the calculator |

## Precision

Values are 64-bit floating-point numbers, shown to 15 significant digits. The largest is about 1.8e308, so factorials work up to `170!`. In degrees, whole quarter turns are exact: `180 sin` is 0, and `90 tan` is an error, not a very large number.

## Compared with the HP-15C

CCalc does not copy the HP-15C key for key. The stack has no limit, numbers have 15 digits instead of 10, and `%` uses up both of its values. `solve` and `area` work to full accuracy whatever the display shows, and leave only the answer on the stack.

It does not have complex numbers, matrices, or tests and loops in programs. The HP-15C keeps everything when you switch it off, but CCalc keeps only the registers and programs.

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
| `MemoryFile.h`, `MemoryFile.cpp` | the file that keeps registers and programs between sessions |
| `Numerics.h`, `Numerics.cpp` | finding roots and integrals |
| `main.cpp` | connects these, prints the stack and help, and handles command-line arguments |
| `CCalc.rc`, `CCalc.ico` | the program's icon |

To add a function, add a line to the table in `Calculator::commands()`. Help, colouring and completion pick it up from there:

```cpp
{ "Arithmetic", "half", "", "x / 2", [](double x) { return x / 2.0; } },
```

The fields are the group, the name, another name if there is one, the help text and the function. A function of two values takes `(double y, double x)`.

## Licence

CCalc is released under the MIT License. See [LICENSE.txt](LICENSE.txt).
