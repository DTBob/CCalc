# CCalc

CCalc is a scientific calculator for the Windows console that uses reverse Polish notation (RPN). It is written in C++20 and has no dependencies beyond the standard library and Windows itself. Many of its features come from the [HP-15C](https://en.wikipedia.org/wiki/HP-15C), a classic programmable scientific calculator, and its financial functions come from the [HP-12C](https://en.wikipedia.org/wiki/HP-12C).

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
- There are registers to keep values in, statistics with line fitting, and small programs that can make decisions and repeat steps
- It can solve equations and work out integrals
- It works with complex numbers, such as the square root of -1
- It can work out loans, savings, investments, bonds, depreciation and dates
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

Run `CCalc` with no arguments. The prompt shows the angle mode: `DEG>`, `RAD>` or `GRAD>`. It starts in degrees. In [complex mode](#complex-numbers) it also says `COMPLEX`.

### Typing numbers and commands

Type a number and press Enter to put it on the stack. You can also put several numbers and commands on one line.

Spaces are only needed between two numbers, and between a name and a number or name after it: `30sin`, `2 3 4*+` and `9 sqrt 2*` all work. Upper and lower case are the same. Numbers can have an exponent, as in `2.5e-3`.

### When a command runs

A command runs as soon as more typing could not change its meaning. `200+` adds the moment you press `+`, and `16sqrt` runs on the `t`. These wait for Space or Enter:

- a name that could become a longer one, such as `sin`, which could be `sinh`
- a `-` at the start of a line or after a space, which could be the start of `-5`
- `2e-` and `2e+`, which could be the start of an exponent

Some commands need one more character, such as the 2 in `fix 2` or the a in `sto a`. They run as soon as you type it, and the space before it can be left out if it is a digit: `fix2`. `sto` and `rcl` wait for Space after f, n, p or r, which could be the start of a [longer name](#loans-and-savings) such as `pv`.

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
| F1 to F10 | run a [program](#programs): F1 to F9 are short for `gsb 1` to `gsb 9`, and F10 for `gsb 0` |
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

`undo` puts the stack back as it was before the last line, and also the registers, the statistics, complex mode and the financial values. A command that ran by itself counts as a line. Only one step is remembered, so a second `undo` brings the change back.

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

## Complex numbers

`i` joins two numbers into a complex one, with the real part first. You can then use it like any other number:

```
DEG> 3 4 i
   1:                      3 + 4i   3 4 i
DEG COMPLEX> 1 -2 i *
   1:                     11 - 2i   3+4i 1-2i *
```

This also turns on complex mode, which the prompt shows. In this mode, commands give a complex answer where there is no real one. You can turn it on yourself with `complex`:

```
DEG> -4 sqrt
  Error: sqrt: the answer is a complex number (type complex to allow that)
   1:                     -4
DEG> complex
   1:                     -4
DEG COMPLEX> sqrt
   1:                      0 + 2i   -4 sqrt
```

`real` turns it off again. It keeps only the real part of every number on the stack.

To take a number apart, `re` gives the real part and `im` the imaginary part. `re<>im` exchanges the two, and `conj` changes the sign of the imaginary part. Registers can hold complex numbers too.

In complex mode, `sin`, `cos`, `tan` and their inverses always work in radians, even if the prompt says `DEG`. The note beside the answer reminds you.

`topolar` and `torect` do use the angle mode. In complex mode they convert one complex number, where the polar form has the radius as its real part and the angle as its imaginary part. This adds 2 at 65° to 3 at 40°, and gives the answer as a radius and an angle:

```
DEG> fix 2
  (empty)
DEG> 2 65 i torect
   1:                   0.85 + 1.81i   2+65i torect (x, y)
DEG COMPLEX> 3 40 i torect + topolar
   1:                   4.89 + 49.96i   3.14336985283833+3.74097840313292i topolar (radius, angle)
```

If real numbers have a real answer, that is what you get, so `-8 3 root` is still -2. Otherwise, where there are several answers, you get the principal one: `-8 3 inv ^` is 1 + 1.73i in complex mode.

Some commands need real numbers and give an error for complex ones: `mod`, percentages, factorials, statistics, probability, financial functions, conversions such as `todeg`, and tests that ask which number is larger. The rounding commands work on each part separately.

## Financial functions

These work like the keys of the HP-12C. `fix 2` shows money in the usual way.

Signs matter: money you receive is positive, and money you pay out is negative. A loan you take out is positive, because you receive it, and your payments are negative.

### Loans and savings

Five values describe a loan or a savings plan. Enter the ones you know, and CCalc works out another:

| Command | Value |
| --- | --- |
| `n` | how many periods there are, usually months |
| `i%` | the interest rate for each period, as a percentage |
| `pv` | present value: the amount at the start, such as the loan |
| `pmt` | the payment in each period |
| `fv` | future value: the amount at the end |

If you pay monthly, `years` stores a number of years in n as months, and `apr` stores a yearly rate in i% as a monthly one. This is a loan of 250,000 for 30 years at 6% a year. The second `pmt` shows what the payment would be at 7%:

```
DEG> fix 2
  (empty)
DEG> 30 years 6 apr 250000 pv
  n 360.00  i% 0.50  pv 250000.00  pmt 0.00  fv 0.00
  (empty)
DEG> pmt
  n 360.00  i% 0.50  pv 250000.00  pmt -1498.88  fv 0.00
   1:               -1498.88   pmt
DEG> 7 apr pmt
  n 360.00  i% 0.58  pv 250000.00  pmt -1663.26  fv 0.00
   2:               -1498.88   pmt
   1:               -1663.26   pmt
```

A command such as `pmt` stores the number before it. Straight after another of these commands it works out its own value instead, and also if the stack is empty. So if you have done some other sum in between, type it twice: the first one stores and the second one works it out.

The line above the stack shows all five values, so that you can see if one is left over from an earlier problem. `finclear` sets them all to 0.

Saving 100 a month for 10 years at 5% gives:

```
DEG> fix 2
  (empty)
DEG> 10 years 5 apr -100 pmt fv
  n 120.00  i% 0.42  pv 0.00  pmt -100.00  fv 15528.23
   1:               15528.23   fv
```

Payments come at the end of each period. `beg` moves them to the start, and `end` moves them back.

As on the HP-12C, `n` is rounded up to a whole number, because a smaller last payment is still a payment. The note beside it shows the exact answer. `fv` then tells you how much too much a full last payment would be:

```
DEG> fix 2
  (empty)
DEG> 6 apr 250000 pv -2000 pmt n
  n 197.00  i% 0.50  pv 250000.00  pmt -2000.00  fv 0.00
   1:                 197.00   n (rounded up from 196.656)
DEG> fv
  n 197.00  i% 0.50  pv 250000.00  pmt -2000.00  fv 687.16
   2:                 197.00   n (rounded up from 196.656)
   1:                 687.16   fv
```

If you enter an n that is not whole, the fraction is a part period before the first whole one, such as the days between getting a loan and the start of the first month. It earns simple interest, or compound interest after `oddcomp`.

`rcl` and `sto` also work with these values: `rcl pv`, `rcl pmt` and `rcl fv`. For n and i% use the longer names, `rcl nper` and `rcl rate`, because `rcl n` and `rcl i` are ordinary registers. In a program that takes its numbers from the stack, use `sto`, which always stores:

```
DEG> lbl m sto nper drop sto rate drop sto pv drop 0 fv pmt rtn
  (empty)
DEG> fix 2 250000 0.5 360 gsb m
  n 360.00  i% 0.50  pv 250000.00  pmt -1498.88  fv 0.00
   1:               -1498.88   250000 0.5 360 gsb m
```

### Interest and principal

`amort` makes a number of payments, and splits them into interest (level 1) and principal (level 2). It also changes pv to what is still owed, and adds the payments to n, so set n to 0 first. This is the first year of the loan above:

```
DEG> fix 2
  (empty)
DEG> 30 years 6 apr 250000 pv pmt
  n 360.00  i% 0.50  pv 250000.00  pmt -1498.88  fv 0.00
   1:               -1498.88   pmt
DEG> 0 n 12 amort
  n 12.00  i% 0.50  pv 246929.94  pmt -1498.88  fv 0.00
   3:               -1498.88   pmt
   2:               -3070.06   12 amort (principal)
   1:              -14916.50   12 amort (interest)
```

Another `12 amort` gives the second year. The interest in each payment is rounded to what the display shows, so with `fix 2` it is in whole cents, as lenders do it.

`dayint` gives simple interest for n days at i% a year. It leaves the interest for a 360-day year on level 1 and the principal on level 2, so that `+` gives the total. The interest for a 365-day year is on level 3.

### Investments

For amounts that differ from one period to the next, enter each cash flow in order. `cf0` starts the list with what happens now, and `cfj` adds the next one. If an amount comes several times in a row, enter how many times with `nj`.

This investment costs 80,000 and 500 more in the first year. It then brings in 4,500 a year for three years and 130,000 in the fifth:

```
DEG> fix 2
  (empty)
DEG> -80000 cf0 -500 cfj 4500 cfj 3 nj 130000 cfj
  cash flow 3: 130000.00
  (empty)
DEG> 10 i% npv
  n 0.00  i% 10.00  pv 10438.71  pmt 0.00  fv 0.00
   1:               10438.71   npv
DEG> irr
  n 0.00  i% 12.86  pv 10438.71  pmt 0.00  fv 0.00
   2:               10438.71   npv
   1:                  12.86   irr
```

`npv`, the net present value, is what all of it is worth now if money earns 10% elsewhere. `irr`, the internal rate of return, is the rate that would make that 0. If other rates would too, the note beside it lists them.

`mem` lists the cash flows. To change one, press Up to get the line back.

### Bonds

`price` and `ytm` are for bonds that pay interest twice a year and 100 at the end. Store the yearly interest rate of the bond, its coupon, with `pmt`. Then enter the date you buy it and the date it ends. `price` needs the yield you want in i%, and `ytm`, the yield to maturity, needs the price in pv:

```
DEG> fix 2 mdy
  (empty)
DEG> 8.25 i% 6.75 pmt
  n 0.00  i% 8.25  pv 0.00  pmt 6.75  fv 0.00
  (empty)
DEG> 4.282004 6.042018 price
  n 0.00  i% 8.25  pv 87.62  pmt 6.75  fv 0.00
   2:                   2.69   4.282004 6.042018 price (interest due)
   1:                  87.62   4.282004 6.042018 price
```

The buyer also pays the interest since the last coupon, on level 2. `+` gives the total.

### Depreciation

Store the cost with `pv`, the value at the end with `fv` and the life in years with `n`. Then enter the year you want, and `sl` for straight line, `soyd` for sum of the years' digits or `db` for declining balance. For `db`, also store the factor with `i%`, such as 200 for double declining balance:

```
DEG> fix 2
  (empty)
DEG> 10000 pv 500 fv 5 n 200 i%
  n 5.00  i% 200.00  pv 10000.00  pmt 0.00  fv 500.00
  (empty)
DEG> 1 db
   2:                5500.00   1 db (still to come)
   1:                4000.00   1 db
```

Level 1 is the depreciation in that year, and level 2 is what is left for the years after it. `db` stops when it reaches the value at the end.

### Dates

A date is typed as one number. With the day first, 7 April 2004 is `7.042004`, and with the month first it is `4.072004`. CCalc starts with the order that Windows uses for your region. `dmy` puts the day first and `mdy` the month.

`date` adds a number of days to a date, and `days` counts the days between two dates:

```
DEG> dmy
  (empty)
DEG> 14.052004 120 date
   1:              11.092004   14.052004 120 date (Saturday 11 Sep 2004)
DEG> clear 25.122026 1.012027 days
   2:                      6   25.122026 1.012027 days (30-day months)
   1:                      7   25.122026 1.012027 days (25 Dec 2026 to 1 Jan 2027)
```

Level 2 is the count if every month had 30 days, which some interest calculations use. Dates can be from 15 October 1582 to the end of 9999. In a script or a program, put `dmy` or `mdy` first, so that it works the same on every PC.

## Programs

A program is a series of steps with a name, which is one digit or letter. `lbl` starts it and `rtn` ends it. It is stored, not run. `gsb` then runs it on whatever is on the stack:

```
DEG> lbl c 32 - 5 * 9 / rtn
  (empty)
DEG> 212 gsb c
   1:                    100   212 gsb c
```

If you name a program with a digit, a function key runs it. F1 is short for `gsb 1`, so after `lbl 1 32 - 5 * 9 / rtn` you can type 212 and press F1. F2 to F9 run programs 2 to 9, and F10 runs program 0. In the middle of writing a program, the key adds `gsb 1` as a step.

Steps can be numbers and any commands except `undo`, including `sto`, `rcl` and `gsb` for other programs. To change a program, press Up to get its line back, edit it and press Enter. `lbl c rtn`, with no steps, removes it.

### Making decisions

A test compares x with 0 or with y. If it is true, the program goes on to the next step. If it is false, the program skips that step and goes on after it. This program changes the sign of x only if x is negative:

```
DEG> lbl n x<0? chs rtn
  (empty)
DEG> -5 gsb n
   1:                      5   -5 gsb n
DEG> 3 gsb n
   2:                      5   -5 gsb n
   1:                      3
```

The tests are `x=0?`, `x!=0?`, `x<0?`, `x<=0?`, `x>0?` and `x>=0?`, and the same with `y` in place of `0`. They leave the stack as it is. Values that are the same to 15 digits count as equal, so 0.1 + 0.2 is equal to 0.3. For complex numbers, only the tests with `=` and `!=` work.

A `rtn` straight after a test does not end the program. It leaves the program early if the test is true. Any other `rtn` ends the program, so what comes after it is not part of it.

### Repeating steps

`gto` jumps to another place and goes on from there. That can be the start of the same program, as in this one, which finds the greatest common divisor of two numbers:

```
DEG> lbl g mod last swap x!=0? gto g drop rtn
  (empty)
DEG> 48 36 gsb g
   1:                     12   48 36 gsb g
```

It can also be a `lbl` inside the program. This one has a loop that starts at `lbl b`, and adds up the squares of the numbers from x down to 1:

```
DEG> lbl s sto i drop 0 lbl b rcl i sq + dse i gto b rtn
  (empty)
DEG> 10 gsb s
   1:                    385   10 gsb s
```

`dse i` takes 1 from register i. It skips the next step when the count reaches 0, which ends the loop. To count up, or in larger steps, store a number of the form *count.eeess*. The three digits *eee* are where to stop, and *ss* is the size of the step, or 1 if you leave it out. `isg` counts up and skips the next step once the count is past the end, so `1.00902 sto i` with `isg i` counts 1, 3, 5, 7, 9.

If there is no such `lbl` in the program, `gto` goes to the program with that name and does not come back.

A program that has not finished after 5 seconds is stopped, in case it never would. The stack is then as it was before you ran it.

### Stopping for a number

`r/s`, short for run/stop, stops a program so that you can type a number or do some sums. Type `r/s` again to go on. This one adds up as many numbers as you like:

```
DEG> lbl t 0 lbl b r/s + gto b rtn
  (empty)
DEG> gsb t
  Program t is waiting. Type r/s to go on.
   1:                      0   gsb t
DEG> 5 r/s
  Program t is waiting. Type r/s to go on.
   1:                      5   0 5 r/s
DEG> 70 r/s
  Program t is waiting. Type r/s to go on.
   1:                     75   5 70 r/s
DEG> undo
  Program t is waiting. Type r/s to go on.
   1:                      5   0 5 r/s
DEG> 7 r/s
  Program t is waiting. Type r/s to go on.
   1:                     12   5 7 r/s
```

As the example shows, `undo` takes you back to where the program stopped, so that you can correct a number. The program also goes on waiting if it fails after you type `r/s`.

You can use CCalc as normal while a program waits, and even run other programs. If one of those stops as well, it takes the place of the first. Leaving CCalc ends the wait.

A program cannot stop while `solve` or `area` is running it.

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

The program must give a real number. If it uses complex numbers, end it with `re` or `im` to choose one part. The same goes for integrals.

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

CCalc saves the registers and programs whenever they change, and brings them back the next time you start it. You can close the window at any time without losing them. The stack, the statistics, complex mode, the financial values, and the angle and display settings start afresh.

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
> CCalc fix 2 30 years 6 apr 250000 pv pmt
-1498.88
> CCalc lbl a sq 2 - rtn 1 2 solve a
1.4142135623731
```

If several values are left on the stack, each is printed on its own line with level 1 last. Errors go to standard error and the exit code is 1; otherwise it is 0. `CCalc --help` prints the list of commands.

Some shells give special meaning to characters that CCalc uses. Put the expression in quotes, as in `CCalc "2 10^"`, if it contains `^` in cmd, or `*` or `/` in Git Bash. PowerShell needs no quotes for any of the operators. In all of them, `re<>im` and any test that contains `<`, `>` or `!` need quotes. In a batch file, `%` has to be typed twice, or you can use `rate` in place of `i%`.

Input can also be redirected from a file or another program. Each line then runs as if you had pressed Enter after it, without colours or completion.

To give a program the numbers it stops for, type them on the same line, as in `CCalc 250 gsb v 1.1 r/s`. It is an error if a program is still waiting at the end.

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
| `total%`, `t%` | what percentage x is of y |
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
| `topolar` | the point x, y as a radius (level 1) and an angle (level 2); [different in complex mode](#complex-numbers) |
| `torect` | radius x and angle y as the point x (level 1), y (level 2); also different in complex mode |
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

### Complex numbers

| Command | What it does |
| --- | --- |
| `i` | join y and x into y + xi |
| `re<>im` | exchange the real and imaginary parts |
| `re` | the real part |
| `im` | the imaginary part, as a real number |
| `conj` | change the sign of the imaginary part |
| `complex` | turn on complex mode, which allows complex answers |
| `real` | turn it off, and keep only the real parts |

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

### Loans and savings

`n`, `i%`, `pv`, `pmt` and `fv` [store x or work out their value](#loans-and-savings).

| Command | What it does |
| --- | --- |
| `n`, `nper` | the number of periods |
| `i%`, `rate` | the interest rate for each period |
| `pv` | the present value |
| `pmt` | the payment in each period |
| `fv` | the future value |
| `finclear` | set these to 0 and remove the cash flows |
| `years` | store x years in n as months |
| `apr` | store x percent a year in i% as a monthly rate |
| `beg`, `end` | pay at the start or the end of each period |
| `amort` | make x payments: their interest (level 1) and principal (level 2) |
| `dayint` | simple interest for n days: a 360-day year (level 1), the principal (level 2) and a 365-day year (level 3) |
| `oddsimp`, `oddcomp` | simple or compound interest for a part period |

### Cash flows

| Command | What it does |
| --- | --- |
| `cf0` | start a new list with x, the cash flow now |
| `cfj` | add x, the next cash flow |
| `nj` | the last one comes x times in a row |
| `npv` | net present value at i%, also stored in pv |
| `irr` | internal rate of return, also stored in i% |

### Bonds and depreciation

| Command | Result |
| --- | --- |
| `price` | price of a bond bought on date y that ends on date x (level 1) and the interest due (level 2) |
| `ytm` | its yield to maturity |
| `sl` | straight-line depreciation in year x (level 1) and what is still to come (level 2) |
| `soyd` | the same for sum of the years' digits |
| `db` | the same for declining balance |

### Dates

| Command | Result |
| --- | --- |
| `date` | the date x days after the date y |
| `days` | days from the date y to the date x (level 1), and the same with 30-day months (level 2) |
| `dmy` | type dates as dd.mmyyyy |
| `mdy` | type dates as mm.ddyyyy |

### Programs

| Command | What it does |
| --- | --- |
| `lbl p` | start a program, or mark a place inside one |
| `rtn` | end it, or leave it early if it comes after a test |
| `gsb p`, `run p` | run it |
| `solve p` | find where it gives 0, starting from the guesses y and x |
| `area p` | its integral from y to x |
| `r/s` | in a program, stop and wait; at the prompt, go on with the program that is waiting |

### Tests and loops

These only work inside a program.

| Command | What it does |
| --- | --- |
| `x=0?`, `x!=0?` | run the next step only if x is 0, or is not 0 |
| `x<0?`, `x<=0?` | only if x is less than 0, or at most 0 |
| `x>0?`, `x>=0?` | only if x is more than 0, or at least 0 |
| `x=y?`, `x!=y?` | only if x is equal to y, or is not |
| `x<y?`, `x<=y?` | only if x is less than y, or at most y |
| `x>y?`, `x>=y?` | only if x is more than y, or at least y |
| `gto p` | go on from `lbl p` |
| `dse r` | count down in a register, and skip the next step at the end |
| `isg r` | count up in a register, and skip the next step after the end |

### Other

These only work alone on a line.

| Command | What it does |
| --- | --- |
| `mem` | show the registers, statistics, programs and financial values |
| `help`, `?` | list the commands |
| `quit`, `exit` | leave the calculator |

## Precision

Values are 64-bit floating-point numbers, shown to 15 significant digits. The largest is about 1.8e308, so factorials work up to `170!`. In degrees, whole quarter turns are exact: `180 sin` is 0, and `90 tan` is an error, not a very large number.

## Compared with the HP-15C

CCalc does not copy the HP-15C key for key. The stack has no limit, numbers have 15 digits instead of 10, and `%` uses up both of its values. `solve` and `area` work to full accuracy whatever the display shows, and leave only the answer on the stack.

Programs can run each other up to 100 levels deep instead of 7. A line in CCalc holds a whole program, so `lbl` names are its own, and `gto` looks for them there first.

Complex numbers follow the HP-15C, including radians for `sin` and the choice of answer where there are several. But CCalc always shows both parts, `chs` changes the sign of both, and a register holds the whole number. Where the HP-15C would ignore the imaginary part, CCalc gives an error.

It does not have matrices, flags or indirect addressing. The HP-15C keeps everything when you switch it off, but CCalc keeps only the registers and programs.

## Compared with the HP-12C

The financial functions use the HP-12C's formulas, and give the same answers as the worked examples in the chapters of its user's guide that describe them. These things are different:

- `i` makes a complex number, so interest is `i%`. The key marked INT is `dayint`, because `int` is the whole part of a number. The keys marked 12x and 12÷ are `years` and `apr`.
- A number that you store is taken off the stack.
- The financial values and cash flows are cleared when you leave CCalc.
- Cash flows have a list of their own, as long as you like, and do not use the registers or n. There is no way to change one in the middle.
- If several interest rates fit, `irr` and `i%` give the lowest one that is not negative and list the others. The HP-12C may ask you for a guess.
- Bonds can end on any day of the month. If a coupon would fall on a day that does not exist, such as 31 February, it is paid on the last day of that month.
- `date` gives an ordinary number, and shows the day of the week in the note beside it.

It does not have the weighted mean.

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
| `Finance.h`, `Finance.cpp` | interest, cash flows, bonds, depreciation and dates |
| `LineEditor.h`, `LineEditor.cpp` | console input: keys, colours, completion and history |
| `MemoryFile.h`, `MemoryFile.cpp` | the file that keeps registers and programs between sessions |
| `Numerics.h`, `Numerics.cpp` | finding roots and integrals |
| `main.cpp` | connects these, prints the stack and help, and handles command-line arguments |
| `CCalc.rc`, `CCalc.ico` | the program's icon |

To add a function, add a line to the table in `Calculator::commands()`. Help, colouring and completion pick it up from there:

```cpp
{ "Arithmetic", "half", "", "x / 2", [](double x) { return x / 2.0; } },
```

The fields are the group, the name, another name if there is one, the help text and the function. A function of two values takes `(double y, double x)`. To make it work with complex numbers too, wrap it as in `ComplexUnary{ [](auto x) { return x / 2.0; } }`, or `ComplexBinary` for two values.

## Licence

CCalc is released under the MIT License. See [LICENSE.txt](LICENSE.txt).
