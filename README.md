# Shopping Cart Optimizer (0-1 Knapsack vs Greedy)

A console program in C that fills a shopping cart with the most valuable items
that fit, and shows the working step by step. It solves the problem two ways and
compares them:

| Method | Items | Technique | Time | Space |
|---|---|---|---|---|
| **DP 0-1 Knapsack** | whole items only | 2D table `V[i, s]` + backtracking | O(n * S) | O(n * S) |
| **Greedy Partial (fractional) Knapsack** | items can be split | sort by value density (v / w) | O(n log n) | O(n) |

## Features

- Colored, boxed text menus with a back option on every screen
- DP table with traceback path, step-by-step TAKE / SKIP trace and a capacity bar
- Greedy calculation table (item, value, weight, remaining weight), written like a hand solution
- Comparison mode: DP 0-1 vs Greedy, with an explanation of why they differ
- Save a cart to a text file and load it again
- Input checking and edge-case diagnostics (empty cart, zero capacity, duplicates, ties)

## Build and run

Needs a C compiler (GCC or Clang).

```bash
make          # builds ./shopping_cart
./shopping_cart
```

Without make:

```bash
gcc -O2 -Wall -Wextra -std=c99 shopping_cart.c -o shopping_cart -lm
```

On Windows use MinGW or MSYS2 with the same command, then run `shopping_cart.exe`.
Use Windows Terminal or a recent console so the colors display.

## How to use

1. Choose **Enter Shopping Cart**: give the number of items, the capacity, then each item's name, size (weight) and value (profit).
2. Choose a method: DP 0-1, Greedy Partial, or Comparison Mode.
3. Use **Enter** for the next page, **B** to go back and **M** to jump to the menu.
4. Type **B** at any entry prompt to cancel without changing the cart.

Limits: up to 100 items, capacity up to 10000, size up to 10000, value up to 100000.

To try it quickly, pick **File** from the menu, choose **Load**, and enter `sample_cart.txt`.

## Example

`sample_cart.txt` is a 6-item cart with capacity 16:

| Item | Value | Weight | Density |
|---|---|---|---|
| 1 | 6 | 6 | 1.00 |
| 2 | 2 | 10 | 0.20 |
| 3 | 1 | 3 | 0.33 |
| 4 | 8 | 5 | 1.60 |
| 5 | 3 | 1 | 3.00 |
| 6 | 5 | 3 | 1.67 |

Greedy Partial takes items in density order:

```
Item | Value          | Weight | Remaining weight
5    | 3              | 1      | 16 - 1 = 15
6    | 5              | 3      | 15 - 3 = 12
4    | 8              | 5      | 12 - 5 = 7
1    | 6              | 6      | 7 - 6 = 1
3    | 1 x 1/3 = 0.33 | 1      | 1 - 1 = 0
Total| 22.33          | 16
```

DP 0-1 (whole items only) selects items {1, 4, 5, 6} for a value of **22**.
Greedy gets 22.33 because it may split the last item. That is the fractional
bound, so it is never lower than the 0-1 answer.

## Saved file format

A saved cart is a plain, aligned text file that you can also edit by hand:

```
SHOPPING_CART_V1
Maximum capacity : 16
Number of items  : 6

Item Name         Size      Profit
-----------------------------------
Item_1               6           6
...
```

Item names may contain spaces. Loading checks the whole file and keeps your
current cart if anything is wrong.

## Project layout

```
shopping_cart.c   program source
Makefile          make / make run / make clean
sample_cart.txt   example cart to load
```

## License

MIT, see [LICENSE](LICENSE).
