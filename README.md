# CCalc

CCalc is a scientific calculator for the Windows console that uses reverse Polish notation (RPN). It is written in C++20 and has no dependencies beyond the standard library and Windows itself. Its keys, functions and programs follow the [HP-15C](https://en.wikipedia.org/wiki/HP-15C), a classic programmable scientific calculator, and its financial side follows the [HP-12C](https://en.wikipedia.org/wiki/HP-12C).

```
DEG> 100
   Y:                    100
   X:                    100
DEG> 200+
   X:                    300   100 200 +
DEG> 3/
   X:                    100   300 3 /
```

- Commands run as soon as you finish typing them, usually without pressing Enter
- Input is coloured as you type, and mistakes show in red
- Matching commands are listed as you type, and Tab completes them
- The stack has no limit, and shows which operation gave each value
- Numbers can be shown with fixed decimals, or in scientific or engineering notation
- There are registers to keep values in, statistics with line fitting, and programs that can make decisions and repeat steps
- It can solve equations and work out integrals
- It draws graphs of functions, in the console too
- It works with complex numbers, such as the square root of -1
- It calculates with matrices, and solves systems of linear equations
- It can work out loans, savings, investments, bonds, depreciation and dates
- Registers, matrices and programs are still there the next time you start it
- Expressions can also be given on the command line, for quick sums and scripts
- If you would rather click, there is [a window](#the-window) with keys laid out like those of the HP-15C and HP-12C
- This guide is part of the program: [type `guide`](#this-guide-in-the-window) to read it while you calculate

## Download

Get `CCalc.exe` from the [latest release](https://github.com/DTBob/CCalc/releases/latest) and run it. There is nothing to install, and the only file it creates is the one that [keeps your registers, matrices and programs](#between-sessions). It needs 64-bit Windows 10 or later.

Windows may show a warning the first time you run it. To build it yourself instead, see [Building](#building).

## How RPN works

You enter the numbers first and the operation after them. Numbers wait on a stack, and each command takes what it needs from it and puts its result back. There are no brackets and no rules about which operation goes first.

To work out (3 + 4) × 5:

```
DEG> 3
   Y:                      3
   X:                      3
DEG> 4+
   X:                      7   3 4 +
DEG> 5*
   X:                     35   7 5 *
```

As on the HP calculators, the last value is called X, and the ones above it Y, Z and T. Those have only these four, but the stack of CCalc goes on with 5, 6, 7 and so on. In the command list below, *x* and *y* are the values in X and Y, so `10 4 -` gives 6.

Enter puts a number on the stack and copies it. The next number you type takes the place of the copy, so `3` Enter `4` leaves 3 in Y and 4 in X. The copy is handy when you need a number twice: `3` Enter `*` is 3 × 3.

## Using it interactively

Run `CCalc` with no arguments. The prompt shows the angle mode: `DEG>`, `RAD>` or `GRAD>`. It starts in degrees. In [complex mode](#complex-numbers) it also says `COMPLEX`, in [USER mode](#one-element-after-another) `USER`, in [program mode](#programs) it says `PRGM`, and `FIN` at the start means that programs [work as on the HP-12C](#programs-of-the-hp-12c).

### Typing numbers and commands

Type a number and press Enter to put it on the stack. You can also put several numbers and commands on one line.

Spaces are only needed between two numbers, and between a name and a number or name after it: `30sin`, `2 3 4*+` and `9 sqrt 2*` all work. Upper and lower case are the same. Numbers can have an exponent, as in `2.5e-3`.

### When a command runs

A command runs as soon as more typing could not change its meaning. `200+` adds the moment you press `+`, and `16sqrt` runs on the `t`. These wait for Space or Enter:

- a name that could become a longer one, such as `sin`, which could be `sinh`
- a `-` at the start of a line or after a space, which could be the start of `-5`
- `2e-` and `2e+`, which could be the start of an exponent

Some commands need one more thing, such as the 2 in `fix 2` or the a in `sto a`. They run as soon as you type it, and the space before it can be left out if it is a digit: `fix2`. `sto` and `rcl` wait for Space after f, n, p or r, which could be the start of a [longer name](#loans-and-savings) such as `pv`.

These wait for Enter:

- numbers with no command after them
- a line with a mistake in it, and anything typed in the middle of a line
- `quit` and `exit`
- a [program](#programs), unless you end it with `rtn`

Pressing Enter on an empty line copies X, as the ENTER key does.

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

Any key stops a program that is running, and `r/s` then goes on with it.

### The stack

The stack is shown after every line, with X at the bottom. Only the last 10 values are shown, but there is no limit on how many it holds.

Beside each value is the operation that gave it. Numbers you typed have nothing beside them. The note stays with its value when you use `swap`, `roll`, `enter` or `undo`.

### Mistakes

If a line has a mistake in it, none of it runs. If a command cannot give a result, the line stops there and the command's values stay on the stack:

```
DEG> 5 0/
  Error: /: division by zero
   Y:                      5
   X:                      0
```

`clx` replaces X with 0, and the next number you type takes the place of that 0. So after a wrong number, type `clx` and then the right one. `drop` removes X altogether.

`undo` puts the stack back as it was before the last line, and also the registers, the statistics, complex mode and the financial values. A command that ran by itself counts as a line. Only one step is remembered, so a second `undo` brings the change back.

## The window

Type `ui` to open a window that shows the stack, the line you are typing, and keys to click. It starts with the stack you have. When you close it, you are back at the prompt with the stack as you left it. Make the window taller to see more of the stack. `CCalc ui` opens only the window and does not keep the command prompt busy, so it is also what to use in a shortcut.

There are two pages. The keys of the Scientific page are those of the HP-15C, and the keys of the Financial page those of the HP-12C. For a gold or blue function, press `f` or `g` first. Rest the mouse on a key to see which commands it types.

A key only types its command into the line, so it does the same as typing the command, and you can mix the two. Everything under [Using it interactively](#using-it-interactively) works here too, apart from Ctrl+C. The window has these keys of its own:

| Key | What it does in the window |
| --- | --- |
| Ctrl+C | copy what you are typing, or X if the line is empty |
| Ctrl+V | paste into the line, without running it |
| Ctrl+Z | the same as the UNDO key |
| Ctrl+Tab | go to the other page |
| Ctrl+P | print the help or the guide, while it is open |

These are worth knowing:

- UNDO is in the place of ON.
- After a key such as STO, GSB or FIX, the line waits for a digit. The keys marked A to E also give their letter then, without `f`. On the Financial page, STO and RCL also take n, i, PV, PMT and FV.
- STO, `+`, 1 adds to register 1, as typing `sto+ 1` does. It works with −, × and ÷ too, and with RCL.
- USER makes the keys A to E run programs a to e without `f`, and makes STO and RCL [go through a matrix](#one-element-after-another).
- STO MATRIX A, RCL DIM A and the like need no `f`. STO `g` A and RCL `g` A are for the element in row Y and column X.
- If X is a matrix, its elements are shown beside the stack. If there is no room for them, MEM shows them.
- ← takes back what you typed last. If the line is empty, it makes X 0.
- CHS and EEX work on the number you are typing. With nothing typed, CHS changes the sign of X.
- PREFIX shows all the digits of X.
- P/R turns program mode on and off. The window then shows the lines of the program with their HP keycodes in place of the stack, and each key adds a line. SST and BST move by a line, and ← deletes one.
- About shows which version this is. Click the address there to see the newest one.
- On the Financial page, `f` and a digit set the number of decimal places. To show as many digits as needed again, type `std`.
- The Financial page has [a program of its own](#programs-of-the-hp-12c). The stack and the registers are the same on both pages.

The window is drawn as a picture, so screen readers cannot read it. Use the console with those.

### Graphs in the window

A [graph](#graphs) takes the place of the keys, and you can go on typing while it is there. Plot starts one: type the limits, press Plot, and then the key with the letter of the program. Graph shows the last one again, or goes back to the keys.

| Mouse or key | What it does to the graph |
| --- | --- |
| point at it | show x and the value of each curve there |
| click | put that x on the stack |
| drag | move the graph |
| wheel, or − and + | zoom in or out |
| Reset | go back to how it was plotted |
| Left, Right | go along the curves; with Ctrl, in larger steps |
| Page Up, Page Down | zoom in or out |
| Home | the same as Reset |
| Esc | go back to the keys |

The keys in this table are for the graph only while nothing is typed. To find where a curve crosses 0, click on each side of that place and type `solve a`. For the area below a part of the curve, click where the part starts and where it ends, and type `area a`.

### This guide in the window

Press Guide, or type `guide`, to read all of this in the window. Like a graph, it takes the place of the keys, and you can go on typing while it is there, to try the examples. Click a chapter on the left to go there. `guide` also works at the prompt of the console, and `CCalc guide` opens only the window, as `CCalc ui` does.

| Mouse or key | What it does to the guide |
| --- | --- |
| wheel, or the scroll bar | move through the text, or through the list of chapters |
| Up, Down | move by two lines |
| Page Up, Page Down | move by a page |
| Home, End | go to the start or the end |
| click a link | go to that part of the guide, or open that web page in your browser |
| Back | return to where you were before you clicked a chapter or a link |
| Esc, or Keys | go back to the keys |

Here too, the keys are for the guide only while nothing is typed. Help is shorter: it is the same summary of the commands that `help` gives in the console.

To print the guide, press Print or Ctrl+P. It is about 30 pages, so the print dialog of Windows lets you choose: All is the whole guide, Selection is only the chapter that you are reading, and Pages takes page numbers, such as 5-8. Help has a Print button too, for its 4 pages. So have `mem` and `list` when you type them in the window, so that you can keep your registers and programs on paper. To get a PDF, choose the printer Microsoft Print to PDF.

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
   X:                   0.67   2 3 /
DEG> rnd
   X:                   0.67   0.666666666666667 rnd
DEG> std
   X:                   0.67   0.666666666666667 rnd
```

`fix` changes to an exponent for numbers that are too large to show in full, or so small that only zeros would be left. Halves round away from zero, so 1.005 with `fix 2` is 1.01.

## Registers

`sto` stores X in a register and leaves it on the stack, and `rcl` brings a value back:

```
DEG> 1.1 sto t
   X:                    1.1
DEG> 250 rcl t *
   Y:                    1.1
   X:                    275   250 1.1 *
```

These are the registers:

- `0` to `9` and `.0` to `.9`, as on the HP-15C
- `a` to `z`, which the HP-15C does not have; once [matrix](#matrices) a has a size, the letter a is for that, and the same goes for b to e
- `i`, the index register, which programs use for counting

They have nothing to do with the names on the stack: `rcl x` recalls the register x, not the value in X.

`(i)` stands for the register whose number is in `i`. Registers `.0` to `.9` are numbers 10 to 19, so with 12 in `i`, `sto (i)` stores in register `.2`. This is also the only way to reach numbers 20 to 65.

`sto+`, `sto-`, `sto*` and `sto/` change the value in a register without recalling it: `5 sto+ a` adds 5 to register a. `rcl+`, `rcl-`, `rcl*` and `rcl/` calculate with a register without putting it on the stack: `rcl+ a` adds it to X. `x<> a` exchanges X with register a. `mem` lists everything that is stored.

`last` recalls X as it was just before the last calculation, which helps when you have used the wrong operation or need the same number again.

## Statistics

Add each pair of values with `sum+`, with y first and then x. X then shows how many pairs there are, and the next number you type takes its place. Then ask for the averages, the standard deviations or the straight line that fits best:

```
DEG> 2 1 sum+
   Y:                      2
   X:                      1   1 sum+ (number of points)
DEG> 4 2 sum+ 5 3 sum+ 4 4 sum+ 5 5 sum+
   6:                      2
   5:                      4
   T:                      5
   Z:                      4
   Y:                      5
   X:                      5   5 sum+ (number of points)
DEG> clear mean
   Y:                      4   mean (y)
   X:                      3   mean (x)
DEG> clear linreg
   Y:                    0.6   linreg (slope)
   X:                    2.2   linreg (intercept)
DEG> clear 6 est
   Y:      0.774596669241483   6 est (r)
   X:                    5.8   6 est
```

`est` gives y on that line for an x, with the correlation in Y, which says how well the line fits. `estx` gives x for a y.

For single values, use `sumx+` instead. To take out a mistake, enter the same values again with `sum-` or `sumx-`.

The sums are in registers 2 to 7, as on the HP-15C, so do not store anything else there. After `financial` they are in registers 1 to 6, as on the HP-12C. `sumclear` sets them to 0 before you start, and empties the stack as well.

## Complex numbers

`i` joins two numbers into a complex one, with the real part first. You can then use it like any other number:

```
DEG> 3 4 i
   X:                      3 + 4i   3 4 i
DEG COMPLEX> 1 -2 i *
   X:                     11 - 2i   3+4i 1-2i *
```

This also turns on complex mode, which the prompt shows. In this mode, commands give a complex answer where there is no real one. You can turn it on yourself with `complex`:

```
DEG> -4 sqrt
  Error: sqrt: the answer is a complex number (type complex to allow that)
   X:                     -4
DEG> complex
   X:                     -4
DEG COMPLEX> sqrt
   X:                      0 + 2i   -4 sqrt
```

`real` turns it off again. It keeps only the real part of every number on the stack. Complex mode is also flag 8, as on the HP-15C, so `sf 8` and `cf 8` do the same.

To take a number apart, `re` gives the real part and `im` the imaginary part. `re<>im` exchanges the two, and `conj` changes the sign of the imaginary part. As on the HP-15C, `chs` changes the sign of the real part only, and `clx` makes only the real part 0. Registers can hold complex numbers too.

In complex mode, `sin`, `cos`, `tan` and their inverses always work in radians, even if the prompt says `DEG`. The note beside the answer reminds you.

`topolar` and `torect` do use the angle mode. In complex mode they convert one complex number, where the polar form has the radius as its real part and the angle as its imaginary part. This adds 2 at 65° to 3 at 40°, and gives the answer as a radius and an angle:

```
DEG> fix 2
  (empty)
DEG> 2 65 i torect
   X:                   0.85 + 1.81i   2+65i torect (x, y)
DEG COMPLEX> 3 40 i torect + topolar
   X:                   4.89 + 49.96i   3.14336985283833+3.74097840313292i topolar (radius, angle)
```

If real numbers have a real answer, that is what you get, so `-8 3 root` is still -2. Otherwise, where there are several answers, you get the principal one: `-8 3 inv ^` is 1 + 1.73i in complex mode.

Some commands need real numbers and give an error for complex ones: `mod`, percentages, factorials, statistics, probability, financial functions and conversions such as `todeg`. The rounding commands work on each part separately.

## Matrices

There are five matrices, `a` to `e`, as on the HP-15C. This solves two equations with two unknowns:

- 3x + 2y = 16
- x - y = 2

Matrix a gets the numbers in front of x and y, and matrix b the numbers on the right. `dim` makes a matrix with as many rows as Y and as many columns as X. `stou` then stores the elements one by one, along each row:

```
DEG> 2 2 dim a matrix 1 clear
  (empty)
DEG> 3 stou a 2 stou a 1 stou a -1 stou a clear
  A 2,2 = -1
  (empty)
DEG> 2 1 dim b matrix 1 clear
  (empty)
DEG> 16 stou b 2 stou b clear
  B 2,1 = 2
  (empty)
DEG> result c
  (empty)
DEG> rcl matrix b rcl matrix a /
   X:               C  2 x 1   B A /
      4
      2
```

So x is 4 and y is 2. A matrix on the stack is just its name and size, such as `C  2 x 1`. The elements of the one in X are listed below it, and `mem` lists all the matrices.

### Calculating with them

`rcl matrix a` puts matrix a on the stack, and `sto matrix b` copies the matrix in X to b. If X is a number, `sto matrix b` puts it in every element of b.

| Command | What it does with matrices |
| --- | --- |
| `+`, `-` | add or subtract two matrices of the same size, or a number and each element |
| `*` | multiply two matrices, or each element by a number |
| `/` | y ÷ x for a matrix y and a number x; if x is a matrix, its inverse times y, which solves equations |
| `inv` | the inverse |
| `chs` | change the sign of every element |
| `matrix 4` | exchange rows and columns |
| `matrix 5` | matrix y with its rows and columns exchanged, times matrix x |
| `matrix 6` | the result matrix minus y times x, to see how accurate a solution is |
| `matrix 7` | the row norm: the largest sum of a row, without the signs |
| `matrix 8` | the Frobenius norm: the square root of the sum of the squares |
| `matrix 9` | the determinant |

Results go to matrix a, until `result` chooses another one. `chs` and `matrix 4` change the matrix itself. A product and `matrix 6` cannot go to one of the matrices that they use, and `/` cannot go to the one it divides by, so for those you need `result` first.

As on the HP-15C, `/` leaves the matrix that it divides by in another form, and `matrix 9` leaves the result matrix in it. This is the LU decomposition, which is shown with two dashes, as in `A-- 2 x 2`. You can go on dividing by it, but to add it to something you need the original, so keep a copy.

If a matrix has no inverse, there is no error. The answer has very large numbers in it, and the note beside it says that the matrix is singular, or very nearly.

### One element after another

`sto a` and `rcl a` are for the ordinary register a, as long as matrix a has no size. Once it has one, they are for one element of the matrix. Register 0 holds its row and register 1 its column, and `matrix 1` makes both 1. Commands such as `sto+ a` and `x<> a` work on that element too.

`stou` and `rclu` do the same, and then change registers 0 and 1 to the next element. After the last one they start again. `user` turns on USER mode, in which `sto a` and `rcl a` do this by themselves:

```
DEG> 2 2 dim a matrix 1 clear
  (empty)
DEG> user
  USER is on: sto a and rcl a go from one element of matrix A to the next
  (empty)
DEG USER> 1 sto a
  A 1,1 = 1
   X:                      1
DEG USER> 2 sto a
  A 1,2 = 2
   Y:                      1
   X:                      2
DEG USER> 3 sto a 4 sto a
  A 2,2 = 4
   T:                      1
   Z:                      2
   Y:                      3
   X:                      4
DEG USER> clear rcl a rcl a
   Y:                      1   rclu a (1,1)
   X:                      2   rclu a (1,2)
DEG USER> user
  USER is off
   Y:                      1   rclu a (1,1)
   X:                      2   rclu a (1,2)
```

To get at an element without using the registers, give its row and column. `rcl yx a` recalls the element in row y and column x, and `sto yx a` stores Z there:

```
DEG> 2 2 dim a 0 sto matrix a clear
  (empty)
DEG> 7 2 1 sto yx a
  A 2,1 = 7
   X:                      7
DEG> clear 2 1 rcl yx a
   X:                      7   2 1 rcl yx a
```

`rcl dim a` gives the size, with the rows in Y and the columns in X. If you change it with `dim`, the elements stay in the same order, along the rows. To remove a matrix, make its size 0 by 0. `matrix 0` removes them all, and `sto a` is then for the register again.

A matrix can have up to 100 rows and 100 columns.

### Complex matrices

The elements are real numbers, so a complex matrix takes two of them for each number. You can enter it as 4 + 3i, 7 - 2i along a row, with the imaginary part after each real part. `perm` changes that to a matrix with all the real parts above all the imaginary parts, and `comb` changes it back.

Such a matrix can be added to another one as it is. Before you multiply or divide by it, or work out its inverse, `matrix 2` changes it to its full form. The inverse is then in the full form too, and `matrix 3` changes that back.

### Matrices in programs

- `stou` and `rclu` skip the next step after the last element. This ends a loop. In USER mode, `sto a` and `rcl a` go into a program as these steps, and the list then has a `u` after the line number.
- `matrix 7` and `matrix 8` are also a test: if X is not a matrix, they skip the next step and leave X as it is.
- `x=0?` is never true for a matrix, and `x=y?` is true if both are the same one. The tests with < and > give an error.
- A matrix can be in a register too, with `rcl matrix a sto 5`. With one in register i, from `rcl matrix a sto i`, `sto (i)` and `dim i` work on that matrix, and `gto i` goes to the label with its letter.

This program adds up all the elements of matrix a:

```
DEG> lbl 1 matrix 1 0 lbl 2 rclu a gto 3 + rtn lbl 3 + gto 2 rtn
  (empty)
DEG> 2 3 dim a 1.5 sto matrix a clear
  (empty)
DEG> gsb 1
   X:                      9   gsb 1
```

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
   Z:                 360.00   30 years
   Y:                   0.50   6 apr
   X:              250000.00
DEG> pmt
  n 360.00  i% 0.50  pv 250000.00  pmt -1498.88  fv 0.00
   T:                 360.00   30 years
   Z:                   0.50   6 apr
   Y:              250000.00
   X:               -1498.88   pmt
DEG> 7 apr pmt
  n 360.00  i% 0.58  pv 250000.00  pmt -1663.26  fv 0.00
   6:                 360.00   30 years
   5:                   0.50   6 apr
   T:              250000.00
   Z:               -1498.88   pmt
   Y:                   0.58   7 apr
   X:               -1663.26   pmt
```

A command such as `pmt` stores the number before it, which stays in X until you type the next one. Straight after another of these commands it works out its own value instead. So if you have done some other sum in between, type it twice: the first one stores and the second one works it out.

The line above the stack shows all five values, so that you can see if one is left over from an earlier problem. `finclear` sets them all to 0.

Saving 100 a month for 10 years at 5% gives:

```
DEG> fix 2
  (empty)
DEG> 10 years 5 apr -100 pmt fv
  n 120.00  i% 0.42  pv 0.00  pmt -100.00  fv 15528.23
   T:                 120.00   10 years
   Z:                   0.42   5 apr
   Y:                -100.00
   X:               15528.23   fv
```

Payments come at the end of each period. `beg` moves them to the start, and `end` moves them back.

As on the HP-12C, `n` is rounded up to a whole number, because a smaller last payment is still a payment. The note beside it shows the exact answer. `fv` then tells you how much too much a full last payment would be:

```
DEG> fix 2
  (empty)
DEG> 6 apr 250000 pv -2000 pmt n
  n 197.00  i% 0.50  pv 250000.00  pmt -2000.00  fv 0.00
   T:                   0.50   6 apr
   Z:              250000.00
   Y:               -2000.00
   X:                 197.00   n (rounded up from 196.656)
DEG> fv
  n 197.00  i% 0.50  pv 250000.00  pmt -2000.00  fv 687.16
   5:                   0.50   6 apr
   T:              250000.00
   Z:               -2000.00
   Y:                 197.00   n (rounded up from 196.656)
   X:                 687.16   fv
```

If you enter an n that is not whole, the fraction is a part period before the first whole one, such as the days between getting a loan and the start of the first month. It earns simple interest, or compound interest after `oddcomp`.

`rcl` and `sto` also work with these values: `rcl pv`, `rcl pmt` and `rcl fv`. For n and i% use the longer names, `rcl nper` and `rcl rate`, because `rcl n` and `rcl i` are ordinary registers. In a program that takes its numbers from the stack, use `sto`, which always stores:

```
DEG> lbl m sto nper drop sto rate drop sto pv drop 0 fv pmt rtn
  (empty)
DEG> clear fix 2 250000 0.5 360 gsb m
  n 360.00  i% 0.50  pv 250000.00  pmt -1498.88  fv 0.00
   Y:                   0.00   250000 0.5 360 gsb m
   X:               -1498.88   250000 0.5 360 gsb m
```

### Interest and principal

`amort` makes a number of payments, and splits them into interest, in X, and principal, in Y. It also changes pv to what is still owed, and adds the payments to n, so set n to 0 first. This is the first year of the loan above:

```
DEG> fix 2
  (empty)
DEG> 30 years 6 apr 250000 pv pmt
  n 360.00  i% 0.50  pv 250000.00  pmt -1498.88  fv 0.00
   T:                 360.00   30 years
   Z:                   0.50   6 apr
   Y:              250000.00
   X:               -1498.88   pmt
DEG> 0 n 12 amort
  n 12.00  i% 0.50  pv 246929.94  pmt -1498.88  fv 0.00
   7:                 360.00   30 years
   6:                   0.50   6 apr
   5:              250000.00
   T:               -1498.88   pmt
   Z:                   0.00
   Y:               -3070.06   12 amort (principal)
   X:              -14916.50   12 amort (interest)
```

Another `12 amort` gives the second year. The interest in each payment is rounded to what the display shows, so with `fix 2` it is in whole cents, as lenders do it.

`dayint` gives simple interest for n days at i% a year. It leaves the interest for a 360-day year in X and the principal in Y, so that `+` gives the total. The interest for a 365-day year is in Z.

### Investments

For amounts that differ from one period to the next, enter each cash flow in order. `cf0` starts the list with what happens now, and `cfj` adds the next one. If an amount comes several times in a row, enter how many times with `nj`.

This investment costs 80,000 and 500 more in the first year. It then brings in 4,500 a year for three years and 130,000 in the fifth:

```
DEG> fix 2
  (empty)
DEG> -80000 cf0 -500 cfj 4500 cfj 3 nj 130000 cfj
  cash flow 3: 130000.00
   5:              -80000.00
   T:                -500.00
   Z:                4500.00
   Y:                   3.00
   X:              130000.00
DEG> clear 10 i% npv
  n 0.00  i% 10.00  pv 10438.71  pmt 0.00  fv 0.00
   Y:                  10.00
   X:               10438.71   npv
DEG> irr
  n 0.00  i% 12.86  pv 10438.71  pmt 0.00  fv 0.00
   Z:                  10.00
   Y:               10438.71   npv
   X:                  12.86   irr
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
   Y:                   8.25
   X:                   6.75
DEG> clear 4.282004 6.042018 price
  n 0.00  i% 8.25  pv 87.62  pmt 6.75  fv 0.00
   Y:                   2.69   4.282004 6.042018 price (interest due)
   X:                  87.62   4.282004 6.042018 price
```

The buyer also pays the interest since the last coupon, which is in Y. `+` gives the total.

### Depreciation

Store the cost with `pv`, the value at the end with `fv` and the life in years with `n`. Then enter the year you want, and `sl` for straight line, `soyd` for sum of the years' digits or `db` for declining balance. For `db`, also store the factor with `i%`, such as 200 for double declining balance:

```
DEG> fix 2
  (empty)
DEG> 10000 pv 500 fv 5 n 200 i%
  n 5.00  i% 200.00  pv 10000.00  pmt 0.00  fv 500.00
   T:               10000.00
   Z:                 500.00
   Y:                   5.00
   X:                 200.00
DEG> clear 1 db
   Y:                5500.00   1 db (still to come)
   X:                4000.00   1 db
```

X is the depreciation in that year, and Y is what is left for the years after it. `db` stops when it reaches the value at the end.

### Dates

A date is typed as one number. With the day first, 7 April 2004 is `7.042004`, and with the month first it is `4.072004`. CCalc starts with the order that Windows uses for your region. `dmy` puts the day first and `mdy` the month.

`date` adds a number of days to a date, and `days` counts the days between two dates:

```
DEG> dmy
  (empty)
DEG> 14.052004 120 date
   X:              11.092004   14.052004 120 date (Saturday 11 Sep 2004)
DEG> clear 25.122026 1.012027 days
   Y:                      6   25.122026 1.012027 days (30-day months)
   X:                      7   25.122026 1.012027 days (25 Dec 2026 to 1 Jan 2027)
```

Y is the count if every month had 30 days, which some interest calculations use. Dates can be from 15 October 1582 to the end of 9999. In a script or a program, put `dmy` or `mdy` first, so that it works the same on every PC.

## Programs

A program is a series of steps that starts with a label and ends with `rtn`. You can type it on one line. It is then stored, not run, and `gsb` runs it on whatever is on the stack:

```
DEG> lbl c 32 - 5 * 9 / rtn
  (empty)
DEG> 212 gsb c
   X:                    100   212 gsb c
```

A label is `0` to `9`, `.0` to `.9`, or any letter but `i`. If you use a digit, a function key runs the program. F1 is short for `gsb 1`, so after `lbl 1 32 - 5 * 9 / rtn` you can type 212 and press F1. F2 to F9 run programs 2 to 9, and F10 runs program 0.

Steps can be numbers and most commands, including `sto`, `rcl` and `gsb` for other programs. To change a program that you typed on one line, press Up to get the line back, edit it and press Enter. It takes the place of the old one. `lbl c rtn`, with no steps, removes it.

### Program mode

You can also enter and change programs as on the HP-15C. `p/r`, short for program/run, turns program mode on and off. In it, nothing runs. Each step you type becomes a line after the current one, which has a `>` in front:

```
DEG> p/r
> 000-
PRGM> lbl a
> 001- 42,21,11   lbl a
PRGM> sq 2 -
  002-    43 11   sq
  003-        2   2
> 004-       30   -
PRGM> rtn
> 005-    43 32   rtn
PRGM> p/r
  (empty)
DEG> 5 gsb a
   X:                     23   5 gsb a
```

After the number of each line comes the code of its keys, as the HP-15C shows it. `42,21,11` is the key in row 4, column 2, then the one in row 2, column 1, and then the one in row 1, column 1: `f` LBL A. A digit is just itself. Commands that the HP-15C does not have show no code. Enter after a number adds an `enter` line as well, as the ENTER key would. To put a point into a number that is there already, type `.` and Enter, which adds only the point.

These commands move through the lines and change them, in program mode or out of it, apart from `del`:

| Command | What it does |
| --- | --- |
| `list` | show all the lines |
| `sst`, `bst` | go to the next or the previous line; outside program mode, `sst` also runs it |
| `gto -005` | go to line 005; `gto -000` goes to the start |
| `del` | delete the current line; only in program mode |
| `prgmclear` | in program mode, delete all the programs; otherwise go to line 000 |

The programs are all in one list, one after another. `gsb a` runs from `lbl a` to the next `rtn`, straight through any other label on the way. If a label is there twice, `gto` and `gsb` go to the next one below the current line, and start again from the top if there is none.

### Making decisions

A test compares x with 0 or with y. If it is true, the program goes on to the next step. If it is false, the program skips that step and goes on after it. This program changes the sign of x only if x is negative:

```
DEG> lbl n x<0? chs rtn
  (empty)
DEG> -5 gsb n
   X:                      5   -5 gsb n
DEG> 3 gsb n
   Y:                      5   -5 gsb n
   X:                      3
```

The tests are `x=0?`, `x!=0?`, `x<0?`, `x<=0?`, `x>0?` and `x>=0?`, and the same with `y` in place of `0`. The TEST key of the HP-15C chooses them by number, and `test 0` to `test 9` do the same. They leave the stack as it is. Values that are the same to 15 digits count as equal, so 0.1 + 0.2 is equal to 0.3. In complex mode, `=` and `!=` compare both parts of the numbers, and the others only the real part.

A program can also remember a decision for later. `sf 1` sets flag 1, `cf 1` clears it, and `f? 1` is a test of whether it is set. Flags go from 0 to 9. Flag 8 is complex mode.

A `rtn` straight after a test leaves the program early if the test is true.

### Repeating steps

`gto` jumps to a label and goes on from there. That can be the start of the same program, as in this one, which finds the greatest common divisor of two numbers:

```
DEG> lbl g mod last swap x!=0? gto g drop rtn
  (empty)
DEG> 48 36 gsb g
   X:                     12   48 36 gsb g
```

It can also be a label further on. This program has a loop that starts at `lbl b`, and adds up the squares of the numbers from x down to 1:

```
DEG> lbl s sto i clx lbl b rcl i sq + dse i gto b rtn
  (empty)
DEG> 10 gsb s
   X:                    385   10 gsb s
```

`dse i` takes 1 from register i. It skips the next step when the count reaches 0, which ends the loop. To count up, or in larger steps, store a number of the form *count.eeess*. The three digits *eee* are where to stop, and *ss* is the size of the step, or 1 if you leave it out. `isg` counts up and skips the next step once the count is past the end, so `1.00902 sto i` with `isg i` counts 1, 3, 5, 7, 9.

`gto i` and `gsb i` use the number in register i: 0 to 9 for those labels, 10 to 19 for `.0` to `.9`, 20 to 24 for `a` to `e`, and a negative number for a line.

Any key stops a program that is running, and `r/s` then goes on with it.

### Stopping for a number

`r/s`, short for run/stop, stops a program so that you can type a number or do some sums. Type `r/s` again to go on. This one adds up as many numbers as you like:

```
DEG> lbl t 0 lbl b r/s + gto b rtn
  (empty)
DEG> gsb t
  Stopped at line 004. Type r/s to go on.
   X:                      0   gsb t
DEG> 5 r/s
  Stopped at line 004. Type r/s to go on.
   X:                      5   0 5 r/s
DEG> 70 r/s
  Stopped at line 004. Type r/s to go on.
   X:                     75   5 70 r/s
DEG> undo
   X:                      5   0 5 r/s
DEG> 7 r/s
  Stopped at line 004. Type r/s to go on.
   X:                     12   5 7 r/s
```

As the example shows, `undo` takes you back to where the program stopped, so that you can correct a number.

You can use CCalc as normal while a program waits. `gsb`, `gto`, `sst` and `p/r` move to another line though, and `r/s` then goes on from there.

`pse` shows x for a second, and then the program goes on by itself.

A program cannot stop while `solve`, `area` or `plot` is running it.

An error stops a program too, and the message says in which line. As on the HP-15C, `r/s` then goes on with the line after that one.

### Solving equations

`solve` finds a value for which a program gives 0. This program is x² - 2, so the answer is the square root of 2:

```
DEG> lbl a sq 2 - rtn
  (empty)
DEG> 1 2 solve a
   Z:   4.44089209850063e-16   1 2 solve a (value there)
   Y:       1.41421356237309   1 2 solve a (nearest other x)
   X:        1.4142135623731   1 2 solve a
```

The two numbers before it are guesses. The answer is usually near them but need not be between them, and other guesses may lead to other answers. As on the HP-15C, Y is another value that was tried very close to the answer, and Z is what the program gives for the answer.

The program finds x in X, Y, Z and T, so it can use it more than once. For x² - 3x - 10, written as (x - 3)x - 10, the steps are `3 - * 10 -`.

The program must give a real number. If it uses complex numbers, end it with `re` or `im` to choose one part. The same goes for integrals.

### Integrals

`area` works out the integral of a program between two limits:

```
DEG> lbl b sq rtn
  (empty)
DEG> 0 3 area b
   T:                      0
   Z:                      3
   Y:                  9e-15   0 3 area b (uncertainty)
   X:                      9   0 3 area b
```

Y is how far the answer could be off, and the limits stay above it. The program can be undefined at the limits themselves, as 1/√x is at 0. The answer is shown only to the digits that can be trusted, and if that is fewer than about six you get an error instead.

Use `rad` for integrals of `sin`, `cos` and so on. In degrees, the answers are not the ones in textbooks.

### Graphs

`plot` draws the graph of a program between two limits. The dots mark where x² - 2 is for each x from -3 to 3:

```
DEG> lbl a sq 2 - rtn
  (empty)
DEG> -3 3 plot a
    |.                                |                                .
    |'.                               |                               .'
    | ':                              |                              :'
    |  ':                             |                             :'
  5 +    :                            |                            :
    |     :.                          |                           :
    |      :.                         |                         .:
    |       '.                        |                        .'
    |        ':                       |                       :'
    |          '.                     |                     .'
    |           ':.                   |                   .:'
    |             '.                  |                  .'
    |               '.                |                .'
  0 +-----------------'.--------------+--------------.''----------------
    |                   ':.           |           .:'
    |                     ''..        |        ..''
    |                        ''':...  |  ...:'''
    |                               '''''
    ++----------+----------+----------+----------+----------+----------+
    -3         -2         -1          0          1          2          3
   Y:                     -3
   X:                      3
```

This is how it looks in a file or another program. In a console, the curve is finer and in colour, and the graph fits the size of the console.

- The limits stay on the stack, so `-3 3 plot a solve a` also looks for a place where the curve crosses 0.
- `plot+ b` adds program b to the graph, up to 6 curves.
- The heights are chosen to show the whole curve. If it has a pole, as 1/x has at 0, they leave out the highest and lowest parts. To choose them yourself, type them before `yrange`, as in `-2 5 yrange`. The next `plot` chooses them again.
- There is a gap where the program gives an error, such as `ln` for a negative x, or a complex number.
- `graph` shows the graph again. It is gone when you close CCalc, unlike the programs.
- A program in a graph keeps the registers and settings it was drawn with, so changing them does not change the curve. Draw it again with `plot`. Or add it once more with `plot+` to compare the two.

As with integrals, use `rad` for the usual graphs of `sin` and `cos`, or give the limits in degrees, as in `0 360 plot a`.

In [the window](#the-window), you can move the graph, zoom in, and read the values of the curves.

### Programs of the HP-12C

The HP-12C has just one program, and no labels. `financial` changes to that way of working, with a separate program that keeps its own lines, and `scientific` goes back. The prompt starts with `FIN` in between. The stack, the registers and all the other commands stay the same. In [the window](#the-window), changing the page does this.

The lines are numbered from 01 to 99. `r/s` runs the program from the current line, and it stops at the end. This one takes 25% off a price, and then 5 more:

```
DEG> financial fix 2
  (empty)
FIN DEG> p/r
> 00-
FIN PRGM> 25 % - 5 -
  01-        2   2
  02-        5   5
  03-       25   %
  04-       30   -
  05-        5   5
> 06-       30   -
FIN PRGM> p/r
  (empty)
FIN DEG> 200 r/s
   X:                 145.00   200 r/s
FIN DEG> 625 r/s
   Y:                 145.00   200 r/s
   X:                 463.75   625 r/s
```

- A new line takes the place of the one after the current line, as on the HP-12C. So to change a line, go to the one before it and type the new step. `del` does not work here.
- `gto 07` is a step that jumps to line 07. `gto 00` goes back to the start and stops.
- `gto .07`, with a point, only moves to that line.
- `prgmclear` deletes the program in program mode, and otherwise goes to line 00.
- `solve`, `area`, `plot`, `gsb` and `lbl` need labels, so they only work with the other programs.

## Between sessions

CCalc saves the registers, matrices and programs whenever they change, and brings them back the next time you start it. That includes the statistics, which are in registers. You can close the window at any time without losing them. The stack, flags, complex mode, the financial values, and the angle and display settings start afresh.

They are in a small text file, `%LOCALAPPDATA%\CCalc\memory.txt`. Nothing in it leaves your PC. To forget everything, close CCalc and delete the file. To keep the file somewhere else, set the environment variable `CCALC_MEMORY` to its full path.

Programs that you saved with CCalc 1.3.0 or earlier are still there. Some commands have changed since then, so CCalc changes their steps where it has to, for them to give the same answers.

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
> CCalc fix 2 30 years 6 apr 250000 pv clear pmt
-1498.88
> CCalc 3 enter 4 + 5 *
35
```

If several values are left on the stack, each is printed on its own line with X last. Commands such as `pv` and `%` leave their numbers on the stack, so use `clear` before the last step, as in the loan above, to print only the answer. Errors go to standard error and the exit code is 1; otherwise it is 0. `CCalc --help` prints the list of commands, and `CCalc --version` the version.

Some shells give special meaning to characters that CCalc uses. Put the expression in quotes, as in `CCalc "2 10^"`, if it contains `^` in cmd, or `*` or `/` in Git Bash. PowerShell needs no quotes for any of the operators. In all of them, `re<>im` and any test that contains `<`, `>` or `!` need quotes. In a batch file, `%` has to be typed twice, or you can use `rate` in place of `i%`.

Input can also be redirected from a file or another program. Each line then runs as if you had pressed Enter after it, without colours or completion. A line that is only a number is therefore copied, as when you type it, and the next number takes the place of the copy.

To give a program the numbers it stops for, type them on the same line, as in `CCalc 250 gsb v 1.1 r/s`. It is an error if a program is still waiting at the end. In a script or on the command line, a program that has not finished after 5 seconds is stopped, in case it never would.

Both ways can use the registers, matrices and programs that you have saved, so `CCalc 212 gsb c` works if you have stored a program c. They never change what is saved: a register, matrix or program set there is gone when CCalc exits. [The window](#the-window) does save them, however you open it.

## Commands

Where a name is followed by *n*, type a digit. For *r* (a [register](#registers)) and *p* (a program or label), type a digit, a digit with a point before it, or a letter. For *m* (a [matrix](#matrices)), type a letter from a to e.

### Arithmetic

| Command | Result |
| --- | --- |
| `+` | y + x |
| `-` | y - x |
| `*` | y × x |
| `/` | y ÷ x |
| `%` | x percent of y; y stays |
| `delta%`, `d%` | percent change from y to x; y stays |
| `total%`, `t%` | what percentage x is of y; y stays |
| `mod` | remainder of y ÷ x, with the sign of x |
| `chs`, `neg` | x with its sign changed; only the real part of a complex number |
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
| `topolar` | the point x, y as a radius (X) and an angle (Y); [different in complex mode](#complex-numbers) |
| `torect` | radius x and angle y as the point x (X), y (Y); also different in complex mode |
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
| `i` | join y and x into y + xi, using only their real parts |
| `re<>im` | exchange the real and imaginary parts |
| `re` | the real part |
| `im` | the imaginary part, as a real number |
| `conj` | change the sign of the imaginary part |
| `complex` | turn on complex mode, which allows complex answers; the same as `sf 8` |
| `real` | turn it off, and keep only the real parts |

### Stack

| Command | What it does |
| --- | --- |
| `enter` | copy X; the next number takes the place of the copy |
| `clx` | make X 0; the next number takes the place of the 0 |
| `dup` | copy X; the next number goes below both |
| `drop` | remove X |
| `swap`, `x<>y` | exchange X and Y |
| `last`, `lstx` | X before the last calculation |
| `roll` | move X to the far end of the stack, as R↓ does |
| `unroll` | bring the value at the far end to X, as R↑ does |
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
| `rcl+ r`, `rcl- r` | add the register to x, or subtract it |
| `rcl* r`, `rcl/ r` | multiply x by the register, or divide it |
| `x<> r` | exchange x and the register |
| `regclear` | set all the registers to 0 |

### Matrices

`+`, `-`, `*`, `/`, `inv`, `chs`, `comb` and `perm` [work with matrices](#calculating-with-them) too.

| Command | What it does |
| --- | --- |
| `dim m` | make a matrix with y rows and x columns, or change its size; `dim i` is for the matrix in register i |
| `rcl dim m` | its rows (Y) and columns (X) |
| `rcl matrix m` | put the matrix on the stack |
| `sto matrix m` | copy the matrix in X, or put the number in X in every element |
| `sto m`, `rcl m` | store or recall the element in row r0 and column r1 |
| `stou m`, `rclu m` | the same, and go on to the next element |
| `sto yx m`, `rcl yx m` | store Z in row y and column x, or recall that element |
| `result m` | put the results of matrix arithmetic in this matrix |
| `sto result`, `rcl result` | the same with the matrix in X, or recall which one it is |
| `matrix 0` | remove all the matrices |
| `matrix 1` | make registers 0 and 1 both 1, for the first element |
| `matrix 2`, `matrix 3` | change a [complex matrix](#complex-matrices) to its full form, or back |
| `matrix 4` to `matrix 9` | [calculate](#calculating-with-them): transpose, transposed y times x, residual, the two norms and the determinant |
| `user` | turn [USER mode](#one-element-after-another) on or off |

### Statistics

With pairs of values, `mean` and `sdev` give the answer for x in X and for y in Y.

| Command | Result |
| --- | --- |
| `sum+`, `sum-` | add or remove the pair y, x; X is then the number of points |
| `sumx+`, `sumx-` | add or remove x alone |
| `mean` | averages |
| `wmean` | average of y weighted by x |
| `sdev` | sample standard deviations, which divide by n - 1 |
| `linreg`, `lr` | the best straight line: its slope (Y) and its value at x = 0 (X) |
| `est` | y on that line for this x, and the correlation (Y) |
| `estx` | x on that line for this y, and the correlation (Y) |
| `corr` | how well the line fits, from -1 to 1 |
| `sumclear` | set the registers with the sums to 0 and empty the stack |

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
| `amort` | make x payments: their interest (X) and principal (Y) |
| `dayint` | simple interest for n days: a 360-day year (X), the principal (Y) and a 365-day year (Z) |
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
| `price` | price of a bond bought on date y that ends on date x (X) and the interest due (Y) |
| `ytm` | its yield to maturity |
| `sl` | straight-line depreciation in year x (X) and what is still to come (Y) |
| `soyd` | the same for sum of the years' digits |
| `db` | the same for declining balance |

### Dates

| Command | Result |
| --- | --- |
| `date` | the date x days after the date y |
| `days` | days from the date y to the date x (X), and the same with 30-day months (Y) |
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
| `r/s` | in a program, stop and wait; otherwise run on from the current line |
| `pse` | in a program, show x for a second |

### Graphs

| Command | What it does |
| --- | --- |
| `plot p` | draw a [graph](#graphs) of a program, with x going from y to x |
| `plot+ p` | add a program to the graph |
| `yrange` | show only the heights from y to x |

### Program lines

| Command | What it does |
| --- | --- |
| `p/r` | turn [program mode](#program-mode) on or off |
| `sst` | go to the next line; outside program mode, run it as well |
| `bst` | go back one line |
| `del` | delete the current line |
| `prgmclear` | delete every line; outside program mode, go to the start |
| `eex` | start an exponent in program mode, as in `5 eex 3`; elsewhere type `5e3` |
| `scientific` | use the programs with labels, as on the HP-15C |
| `financial` | use the program [without labels](#programs-of-the-hp-12c), as on the HP-12C |

### Tests and loops

Apart from `sf`, `cf` and `gto`, these only work inside a program.

| Command | What it does |
| --- | --- |
| `x=0?`, `x!=0?` | run the next step only if x is 0, or is not 0 |
| `x<0?`, `x<=0?` | only if x is less than 0, or at most 0 |
| `x>0?`, `x>=0?` | only if x is more than 0, or at least 0 |
| `x=y?`, `x!=y?` | only if x is equal to y, or is not |
| `x<y?`, `x<=y?` | only if x is less than y, or at most y |
| `x>y?`, `x>=y?` | only if x is more than y, or at least y |
| `test n` | the test that TEST n is on the HP-15C, such as `x>0?` for 1 |
| `f? n` | only if flag n is set |
| `sf n`, `cf n` | set flag n, or clear it |
| `gto p` | go on from `lbl p` |
| `dse r` | count down in a register, and skip the next step at the end |
| `isg r` | count up in a register, and skip the next step after the end |

### Other

These only work alone on a line.

| Command | What it does |
| --- | --- |
| `mem` | show the registers, matrices, statistics, programs and financial values |
| `list` | show the lines of the program |
| `graph` | show the [graph](#graphs) again |
| `ui` | open [the window](#the-window) |
| `guide` | open [this guide](#this-guide-in-the-window) in the window |
| `help`, `?` | list the commands |
| `about`, `version` | show the version of CCalc and its licence |
| `quit`, `exit` | leave the calculator |

## Precision

Values are 64-bit floating-point numbers, shown to 15 significant digits. The largest is about 1.8e308, so factorials work up to `170!`. In degrees, whole quarter turns are exact: `180 sin` is 0, and `90 tan` is an error, not a very large number.

## Compared with the HP-15C

The keys, the stack, ENTER, the registers, the program lines with their keycodes, the labels, tests, flags and loops work as in the HP-15C Owner's Handbook, and its worked examples give the same answers. These things are different:

- The stack has no limit. When the four levels of the HP-15C drop, T copies itself. In CCalc it does not, so a program that fills the stack with ENTER ENTER ENTER may need more of them. `roll` and `unroll` go round the whole stack. If a program from a book uses them, start it with nothing else on the stack.
- Matrices can have up to 100 rows and columns each, where the HP-15C has room for 64 elements in all. They do not take room from registers or programs.
- STO `g` A is `sto yx a` when you type it. Without a size for matrix a, STO A is for register a, which the HP-15C does not have.
- Numbers have 15 digits instead of 10, and go up to 1e308 instead of 1e99.
- `solve` and `area` work to full accuracy whatever the display shows. `solve` also looks further from the guesses, so it may find an answer where the HP-15C gives Error 8.
- `plot` draws graphs, which the HP-15C cannot do.
- Programs can have 999 lines, and run each other up to 100 levels deep instead of 7.
- Numbers in a program that you type on one line take one line each, and not one for each digit.
- CCalc always shows both parts of a complex number, and a register holds the whole number. Most commands that need a real number give an error for a complex one. The HP-15C ignores the imaginary part.
- Errors are messages, not numbers. The values that caused one stay on the stack.
- The HP-15C keeps everything when you switch it off, but CCalc keeps only the registers, matrices and programs.

## Compared with the HP-12C

The financial functions use the HP-12C's formulas, and give the same answers as the worked examples in the chapters of its user's guide that describe them. These things are different:

- `i` makes a complex number, so interest is `i%`. The key marked INT is `dayint`, because `int` is the whole part of a number. The keys marked 12x and 12÷ are `years` and `apr`.
- The financial values and cash flows are cleared when you leave CCalc.
- Cash flows have a list of their own, as long as you like, and do not use the registers or n. There is no way to change one in the middle.
- If several interest rates fit, `irr` and `i%` give the lowest one that is not negative and list the others. The HP-12C may ask you for a guess.
- Bonds can end on any day of the month. If a coupon would fall on a day that does not exist, such as 31 February, it is paid on the last day of that month.
- `date` gives an ordinary number, and shows the day of the week in the note beside it.

## Building

You need Visual Studio 2026 with the "Desktop development with C++" workload. Open `CCalc.slnx` and build, or run this in a Developer PowerShell:

```powershell
msbuild CCalc.slnx /p:Configuration=Release /p:Platform=x64
```

The program is then `x64\Release\CCalc.exe`. For a 32-bit build use `/p:Platform=x86`, which puts it in `Release\CCalc.exe`.

Release builds include the Visual C++ runtime, so `CCalc.exe` can be copied to another PC and run there by itself.

The version number is in `Version.h`. Change it there before a release.

The x64 Release build also signs the program when the author's signing script is on the PC. Anywhere else it skips that step, and the program works the same without a signature.

## The source

| File | Contents |
| --- | --- |
| `Calculator.h`, `Calculator.cpp` | the calculator: the stack, the command table and the rules for reading a line |
| `Command.h` | what an entry in the command table can be |
| `Programs.cpp` | the part of the calculator that keeps, changes and runs programs |
| `MatrixCommands.cpp` | the part of the calculator that works with the matrices a to e |
| `Matrix.h`, `Matrix.cpp` | matrix arithmetic |
| `Finance.h`, `Finance.cpp` | interest, cash flows, bonds, depreciation and dates |
| `Numerics.h`, `Numerics.cpp` | finding roots and integrals |
| `Graph.h`, `Graph.cpp` | graphs: the points of the curves, the heights and the labels |
| `TextGraph.h`, `TextGraph.cpp` | draws a graph with characters, for the console |
| `MemoryFile.h`, `MemoryFile.cpp` | the file that keeps registers, matrices and programs between sessions |
| `InputLine.h`, `InputLine.cpp` | the line being typed: keys, completion and history |
| `Session.h`, `Session.cpp` | what the console and the window share: running a line, colours, help and saving |
| `LineEditor.h`, `LineEditor.cpp` | reads and draws the line in the console |
| `Keypad.h`, `Keypad.cpp` | the keys of the window and what each one types |
| `GraphView.h`, `GraphView.cpp` | the graph in the window |
| `Guide.h`, `Guide.cpp` | reads this file for the window, which shows it as the guide |
| `GuideLayout.h`, `GuideLayout.cpp` | where everything in the guide goes, in the window and on paper |
| `GuideView.h`, `GuideView.cpp` | the guide in the window |
| `GuidePages.h`, `GuidePages.cpp` | the pages of the guide when it is printed |
| `Printer.h`, `Printer.cpp` | the print dialog, and printing text and boxes |
| `ScrollBar.h`, `ScrollBar.cpp` | the scroll bars of the window |
| `Canvas.h`, `Canvas.cpp` | draws boxes, lines and text in the window |
| `Window.h`, `Window.cpp` | the window: where everything is, the mouse and the keyboard |
| `main.cpp` | the console, and the command-line arguments |
| `Version.h` | the version number |
| `CCalc.rc`, `CCalc.ico` | the program's icon, the details that Windows shows for the file, and this file, so that the program contains it |

To add a function, add a line to the table in `Calculator::commands()`. Help, colouring and completion pick it up from there:

```cpp
{ "Arithmetic", "half", "", "x / 2", [](double x) { return x / 2.0; } },
```

The fields are the group, the name, another name if there is one, the help text and the function. A function of two values takes `(double y, double x)`. To make it work with complex numbers too, wrap it as in `ComplexUnary{ [](auto x) { return x / 2.0; } }`, or `ComplexBinary` for two values.

To give it a key in the window too, put it in one of the tables in `Keypad.cpp`.

The window shows only the kinds of Markdown that this file uses: headings, paragraphs, lists with one level, tables, examples, `code`, *emphasis* and links.

## Licence

CCalc is released under the MIT License. See [LICENSE.txt](LICENSE.txt).
