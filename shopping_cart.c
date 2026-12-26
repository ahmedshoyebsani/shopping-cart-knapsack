#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
 
#if defined(_WIN32)
#include <windows.h>
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#endif
 
#define MAX_ITEMS 100
#define MAX_NAME_LEN 48
#define MAX_DP_CELLS 20000000L
#define BOX_WIDTH 66
#define INPUT_BACK (-1)
#define CART_FILE_HEADER "SHOPPING_CART_V1"
#define DEFAULT_CART_FILE "shopping_cart.txt"
 
#define UI_RESET  "\033[0m"
#define UI_BOLD   "\033[1m"
#define UI_DIM    "\033[2m"
#define UI_ACCENT "\033[1;36m"
#define UI_BORDER "\033[1;35m"
#define UI_OK     "\033[1;32m"
#define UI_WARN   "\033[1;33m"
 
static void enable_console_colors(void) {
#if defined(_WIN32)
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        DWORD mode = 0;
        if (GetConsoleMode(hOut, &mode)) {
            SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
#endif
}
 
typedef struct {
    int id;
    char name[MAX_NAME_LEN];
    int size;
    int value;
    double density;
} Item;
 
typedef struct {
    bool valid;
    int max_value;
    int total_weight;
    int selected_count;
    int selected_ids[MAX_ITEMS];
    size_t memory_bytes;
} DPResult;
 
typedef struct {
    bool valid;
    double total_benefit;
    double total_weight;
    int items_used;
    double fractions[MAX_ITEMS];
    Item sorted_items[MAX_ITEMS];
    size_t memory_bytes;
} GreedyResult;
 
static void trim_newline(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}
 
static bool read_line(char *buf, size_t size) {
    if (fgets(buf, (int)size, stdin) == NULL) {
        return false;
    }
    trim_newline(buf);
    return true;
}
 
static int read_int_prompt(const char *prompt, int min_val, int max_val, bool allow_back) {
    char buf[128];
    while (true) {
        printf("%s", prompt);
        fflush(stdout);
        if (!read_line(buf, sizeof(buf))) {
            return min_val;
        }
        char *p = buf;
        while (isspace((unsigned char)*p)) p++;
        if (*p == '\0') {
            printf("  " UI_WARN "[!]" UI_RESET " Empty input detected. Please enter an integer between %d and %d.\n",
                   min_val, max_val);
            continue;
        }
        if (allow_back && tolower((unsigned char)*p) == 'b') {
            char *q = p + 1;
            while (isspace((unsigned char)*q)) q++;
            if (*q == '\0') return INPUT_BACK;
        }
        char *endptr = NULL;
        long val = strtol(p, &endptr, 10);
        while (isspace((unsigned char)*endptr)) endptr++;
        if (*endptr != '\0') {
            printf("  " UI_WARN "[!]" UI_RESET " Invalid input '%s'. Please enter a valid integer.\n", buf);
            continue;
        }
        if (val < min_val || val > max_val) {
            printf("  " UI_WARN "[!]" UI_RESET " Out of range (%ld). Enter a value between %d and %d.\n",
                   val, min_val, max_val);
            continue;
        }
        return (int)val;
    }
}
 
static void clear_screen(void) {
#if defined(_WIN32)
    int rc = system("cls");
    (void)rc;
#else
    printf("\033[2J\033[H");
    fflush(stdout);
#endif
}
 
static void print_rule(void) {
    printf(UI_BORDER "  ------------------------------------------------------------------\n" UI_RESET);
}
 
typedef enum { NAV_NEXT, NAV_BACK, NAV_MENU } Nav;
 
static void box_border(void) {
    printf(UI_BORDER "  +");
    for (int i = 0; i < BOX_WIDTH; i++) putchar('-');
    printf("+\n" UI_RESET);
}
 
static void box_title(const char *title) {
    int len = (int)strlen(title);
    int left = (BOX_WIDTH - len) / 2;
    if (left < 0) left = 0;
    int right = BOX_WIDTH - len - left;
    if (right < 0) right = 0;
    printf(UI_BORDER "  |" UI_RESET "%*s" UI_ACCENT "%s" UI_RESET "%*s" UI_BORDER "|\n" UI_RESET,
           left, "", title, right, "");
}
 
static void box_blank(void) {
    printf(UI_BORDER "  |" UI_RESET "%*s" UI_BORDER "|\n" UI_RESET, BOX_WIDTH, "");
}
 
static void box_option(char key, const char *label) {
    printf(UI_BORDER "  |" UI_RESET "    " UI_ACCENT "[%c]" UI_RESET "  %-*s" UI_BORDER "|\n" UI_RESET,
           key, BOX_WIDTH - 9, label);
}
 
static void print_menu_box(const char *title, const char *const *options, int count,
                           const char *zero_label) {
    box_border();
    box_title(title);
    box_border();
    box_blank();
    for (int i = 0; i < count; i++) box_option((char)('1' + i), options[i]);
    box_blank();
    box_option('0', zero_label);
    box_border();
}
 
static void print_thank_you(void) {
    printf("\n");
    box_border();
    box_title("Thank you! Happy shopping!");
    box_border();
}
 
static Nav page_nav(int page, int total, const char *menu_name) {
    char buf[32];
    if (page + 1 == total) print_thank_you();
    while (true) {
        printf("\n");
        box_border();
        printf("  ");
        if (total > 1) printf(UI_DIM "Page %d/%d   " UI_RESET, page + 1, total);
        if (page + 1 < total) printf(UI_ACCENT "[Enter]" UI_RESET " Next   ");
        if (page > 0) {
            printf(UI_ACCENT "[B]" UI_RESET " Previous page   ");
            printf(UI_ACCENT "[M]" UI_RESET " %s", menu_name);
        } else {
            printf(UI_ACCENT "[B]" UI_RESET " Back to %s", menu_name);
        }
        printf("\n  > ");
        fflush(stdout);
        if (!read_line(buf, sizeof(buf))) return NAV_MENU;
 
        char *p = buf;
        while (isspace((unsigned char)*p)) p++;
        char c = (char)tolower((unsigned char)*p);
        if (c == 'b') return (page > 0) ? NAV_BACK : NAV_MENU;
        if (c == 'm') return NAV_MENU;
        if (c == '\0') return (page + 1 < total) ? NAV_NEXT : NAV_MENU;
        printf("  " UI_WARN "[!]" UI_RESET " Unknown option '%s'.\n", p);
    }
}
 
static void print_page_header(const char *page_title) {
    clear_screen();
    printf("\n");
    box_border();
    box_title(page_title);
    box_border();
}
 
static void print_bar_row(const char *label, double value, double max_val, int bar_width) {
    int filled = 0;
    if (max_val > 1e-12 && value > 0.0) {
        filled = (int)llround((value / max_val) * bar_width);
        if (filled > bar_width) filled = bar_width;
        if (filled < 1) filled = 1;
    }
    printf("  %-20s " UI_BORDER "[" UI_RESET, label);
    printf(UI_ACCENT);
    for (int i = 0; i < filled; i++) putchar('=');
    printf(UI_DIM);
    for (int i = filled; i < bar_width; i++) putchar(' ');
    printf(UI_RESET UI_BORDER "]" UI_RESET " %.2f\n", value);
}
 
static void inspect_cart_edge_cases(const Item *items, int n, int capacity) {
    printf("\n--- Edge-Case & Input Diagnostics ---\n");
    bool any_issue = false;
 
    if (n <= 0) {
        printf("  [Edge Case] Empty shopping list (n = 0). No items available to select.\n");
        any_issue = true;
    }
    if (capacity <= 0) {
        printf("  [Edge Case] Zero/non-positive cart capacity (S = %d). No item can be packed.\n",
               capacity);
        any_issue = true;
    }
 
    if (n > 0 && capacity > 0) {
        int min_size = items[0].size;
        int total_size = 0;
        for (int i = 0; i < n; i++) {
            if (items[i].size < min_size) min_size = items[i].size;
            total_size += items[i].size;
        }
        if (min_size > capacity) {
            printf("  [Edge Case] Unreachable target: smallest item size (%d) exceeds capacity (%d).\n",
                   min_size, capacity);
            printf("              0-1 Knapsack will return 0; Greedy Partial can still take a fraction.\n");
            any_issue = true;
        } else if (total_size <= capacity) {
            printf("  [Note] All %d items fit completely (total size %d <= capacity %d).\n",
                   n, total_size, capacity);
        }
 
        int dup_pairs = 0;
        int dup_names = 0;
        int dup_densities = 0;
        for (int i = 0; i < n; i++) {
            for (int j = i + 1; j < n; j++) {
                if (strcmp(items[i].name, items[j].name) == 0) dup_names++;
                if (items[i].size == items[j].size && items[i].value == items[j].value) dup_pairs++;
                if (fabs(items[i].density - items[j].density) < 1e-9) dup_densities++;
            }
        }
        if (dup_names > 0 || dup_pairs > 0 || dup_densities > 0) {
            printf("  [Edge Case] Duplicates detected: %d duplicate name(s), %d identical (size, value) pair(s), %d tied density pair(s).\n",
                   dup_names, dup_pairs, dup_densities);
            printf("              Handled deterministically via stable tie-breaking by original item ID.\n");
            any_issue = true;
        }
    }
 
    if (!any_issue) {
        printf("  " UI_OK "[OK]" UI_RESET " Valid non-empty input with reachable capacity and distinct items.\n");
    }
}
 
static void print_cart_items(const Item *items, int n, int capacity, const char *scenario_title) {
    printf("\n  " UI_BOLD "Cart:" UI_RESET " %s   " UI_BORDER "|" UI_RESET "   "
           UI_BOLD "Items:" UI_RESET " %d   " UI_BORDER "|" UI_RESET "   "
           UI_BOLD "Capacity:" UI_RESET " %d\n",
           scenario_title, n, capacity);
    printf(UI_BORDER "  +---------+----------------------------+----------+----------+------------+\n" UI_RESET);
    printf(UI_BORDER "  |" UI_RESET " " UI_BOLD "%-7s" UI_RESET " " UI_BORDER "|" UI_RESET " "
           UI_BOLD "%-26s" UI_RESET " " UI_BORDER "|" UI_RESET " "
           UI_BOLD "%8s" UI_RESET " " UI_BORDER "|" UI_RESET " "
           UI_BOLD "%8s" UI_RESET " " UI_BORDER "|" UI_RESET " "
           UI_BOLD "%10s" UI_RESET " " UI_BORDER "|\n" UI_RESET,
           "Items", "Name of the Items", "Size", "Value", "Density");
    printf(UI_BORDER "  +---------+----------------------------+----------+----------+------------+\n" UI_RESET);
 
    if (n <= 0) {
        printf(UI_BORDER "  |" UI_RESET " " UI_DIM "%-69s" UI_RESET " " UI_BORDER "|\n" UI_RESET,
               "(No items in cart)");
    } else {
        for (int i = 0; i < n; i++) {
            printf(UI_BORDER "  |" UI_RESET " %-7d " UI_BORDER "|" UI_RESET " %-26.26s "
                   UI_BORDER "|" UI_RESET " %8d " UI_BORDER "|" UI_RESET " %8d "
                   UI_BORDER "|" UI_RESET " %10.3f " UI_BORDER "|\n" UI_RESET,
                   items[i].id, items[i].name, items[i].size, items[i].value, items[i].density);
        }
    }
 
    printf(UI_BORDER "  +---------+----------------------------+----------+----------+------------+\n" UI_RESET);
}
 
static DPResult solve_dp_01(const Item *items, int n, int S, bool verbose) {
    DPResult res;
    memset(&res, 0, sizeof(res));
 
    if (n <= 0 || S <= 0) {
        res.valid = true;
        if (verbose) {
            print_page_header("DP 0-1 KNAPSACK");
            inspect_cart_edge_cases(items, n, S);
            printf("  Trivial base case (n=%d, S=%d): Optimal Value = 0, Selected = {}.\n", n, S);
        }
        return res;
    }
 
    long cells = (long)(n + 1) * (long)(S + 1);
    if (cells > MAX_DP_CELLS) {
        res.valid = false;
        if (verbose) {
            printf("\n[DP 0-1 Knapsack - Memory Guard Triggered]\n");
            printf("  Required table V[%d][%d] = %ld cells (~%.1f MB) exceeds safety limit.\n",
                   n + 1, S + 1, cells, (double)cells * sizeof(int) / (1024.0 * 1024.0));
            printf("  This illustrates why O(n * S) pseudo-polynomial space degrades at huge S.\n");
        }
        return res;
    }
 
    size_t mem_bytes = (size_t)cells * sizeof(int);
    int *V = (int *)calloc((size_t)cells, sizeof(int));
    if (!V) {
        res.valid = false;
        return res;
    }
 
    int cols = S + 1;
 
    for (int s = 0; s <= S; s++) {
        V[0 * cols + s] = 0;
    }
    for (int i = 1; i <= n; i++) {
        V[i * cols + 0] = 0;
    }
 
    for (int i = 1; i <= n; i++) {
        int s_i = items[i - 1].size;
        int v_i = items[i - 1].value;
        for (int s = 1; s <= S; s++) {
            if (s_i <= s) {
                int include_val = v_i + V[(i - 1) * cols + (s - s_i)];
                int exclude_val = V[(i - 1) * cols + s];
                if (include_val > exclude_val) {
                    V[i * cols + s] = include_val;
                } else {
                    V[i * cols + s] = exclude_val;
                }
            } else {
                V[i * cols + s] = V[(i - 1) * cols + s];
            }
        }
    }
 
    int temp_ids[MAX_ITEMS];
    bool row_taken[MAX_ITEMS + 1];
    int path_col[MAX_ITEMS + 1];
    memset(row_taken, 0, sizeof(row_taken));
    for (int r = 0; r <= MAX_ITEMS; r++) path_col[r] = -1;
 
    int count = 0;
    int i = n, k = S;
    int total_w = 0;
 
    while (i > 0 && k > 0) {
        path_col[i] = k;
        int curr = V[i * cols + k];
        int above = V[(i - 1) * cols + k];
        if (curr != above) {
            row_taken[i] = true;
            temp_ids[count++] = items[i - 1].id;
            total_w += items[i - 1].size;
            k -= items[i - 1].size;
            i -= 1;
        } else {
            i -= 1;
        }
    }
    path_col[0] = k;
 
    res.valid = true;
    res.max_value = V[n * cols + S];
    res.total_weight = total_w;
    res.selected_count = count;
    for (int idx = 0; idx < count; idx++) {
        res.selected_ids[idx] = temp_ids[count - 1 - idx];
    }
    res.memory_bytes = mem_bytes;
 
    if (verbose) {
        print_page_header("DP 0-1 KNAPSACK - TABLE & TRACEBACK");
        inspect_cart_edge_cases(items, n, S);
        printf("\n  Recurrence: V[i, s] = max(V[i-1, s], v_i + V[i-1, s-s_i]) if s_i <= s else V[i-1, s]\n");
 
        int col_list[MAX_ITEMS * 2 + 25];
        int num_cols = 0;
        if (S <= 20) {
            for (int s = 0; s <= S; s++) col_list[num_cols++] = s;
        } else {
            col_list[num_cols++] = 0;
            col_list[num_cols++] = S;
            for (int r = 0; r <= n; r++) {
                if (path_col[r] >= 0 && path_col[r] <= S) col_list[num_cols++] = path_col[r];
            }
            for (int r = 0; r < n && num_cols < MAX_ITEMS * 2 + 20; r++) {
                if (items[r].size >= 0 && items[r].size <= S) col_list[num_cols++] = items[r].size;
            }
            for (int a = 0; a < num_cols; a++) {
                for (int b = a + 1; b < num_cols; b++) {
                    if (col_list[b] < col_list[a]) {
                        int t = col_list[a]; col_list[a] = col_list[b]; col_list[b] = t;
                    }
                }
            }
            int u = 0;
            for (int a = 0; a < num_cols; a++) {
                if (u == 0 || col_list[a] != col_list[u - 1]) col_list[u++] = col_list[a];
            }
            num_cols = u;
        }
 
        int max_cell_val = V[n * cols + S];
        int num_w = 3;
        int tmp_v = (max_cell_val > S) ? max_cell_val : S;
        while (tmp_v >= 1000) { num_w++; tmp_v /= 10; }
        int cell_w = num_w + 3;
 
        printf("\n  DP Table V[i, s] with Traceback  " UI_DIM "([val]* = Traceback Path, (*) = Taken)" UI_RESET "\n");
        if (S > 20) {
            printf("  " UI_DIM "(Compact single-table view: %d key & traceback columns for S = %d)" UI_RESET "\n", num_cols, S);
        }
        printf("\n   i\\s  " UI_BORDER "|" UI_RESET);
        for (int j = 0; j < num_cols; j++) printf(" %*d  ", num_w, col_list[j]);
        printf("\n" UI_BORDER "  -------+" UI_RESET);
        for (int j = 0; j < num_cols; j++) {
            printf(UI_BORDER);
            for (int c = 0; c < cell_w; c++) putchar('-');
            printf(UI_RESET);
        }
        printf("\n");
 
        for (int row = 0; row <= n; row++) {
            if (row > 0 && row_taken[row]) {
                printf("  " UI_OK "(*)%2d" UI_RESET " " UI_BORDER "|" UI_RESET, row);
            } else {
                printf("     %2d " UI_BORDER "|" UI_RESET, row);
            }
            for (int j = 0; j < num_cols; j++) {
                int s = col_list[j];
                if (path_col[row] == s) {
                    printf(UI_ACCENT "[%*d]*" UI_RESET, num_w, V[row * cols + s]);
                } else {
                    printf(" %*d  ", num_w, V[row * cols + s]);
                }
            }
            if (row > 0) {
                printf("  %s (s=%d, v=%d)", items[row - 1].name,
                       items[row - 1].size, items[row - 1].value);
            }
            printf("\n");
        }
 
        printf("\n  " UI_BOLD "Traceback Steps (from i = %d, k = %d):" UI_RESET "\n", n, S);
        int bi = n, bk = S;
        while (bi > 0 && bk > 0) {
            int curr = V[bi * cols + bk];
            int above = V[(bi - 1) * cols + bk];
            if (curr != above) {
                printf("    V[%d,%d]=%d != V[%d,%d]=%d  => " UI_OK "TAKE" UI_RESET " Item %d (%s, s=%d, v=%d); k <- %d - %d = %d\n",
                       bi, bk, curr, bi - 1, bk, above,
                       items[bi - 1].id, items[bi - 1].name,
                       items[bi - 1].size, items[bi - 1].value,
                       bk, items[bi - 1].size, bk - items[bi - 1].size);
                bk -= items[bi - 1].size;
                bi -= 1;
            } else {
                printf("    V[%d,%d]=%d == V[%d,%d]=%d  => " UI_DIM "SKIP" UI_RESET " Item %d (%s)\n",
                       bi, bk, curr, bi - 1, bk, above,
                       items[bi - 1].id, items[bi - 1].name);
                bi -= 1;
            }
        }
 
        printf("\n  " UI_BOLD "DP 0-1 Optimal Summary:" UI_RESET "\n");
        if (count == 0) {
            printf("    Selected Items : NONE (no item fits within capacity S = %d)\n", S);
        } else {
            printf("    Selected Items : { ");
            for (int idx = 0; idx < count; idx++) {
                printf("%d%s", res.selected_ids[idx], (idx + 1 < count) ? ", " : " ");
            }
            printf("}\n");
        }
        printf("    Total Weight   : %d / %d (%.1f%% cart capacity used)\n",
               res.total_weight, S, (S > 0) ? (100.0 * res.total_weight / S) : 0.0);
        printf("    Optimal Value  : " UI_ACCENT "%d" UI_RESET "  |  DP Table Memory: %zu bytes\n",
               res.max_value, res.memory_bytes);
        printf("\n  Cart Capacity Chart:\n");
        print_bar_row("Used Weight / S", (double)res.total_weight, (double)S, 32);
    }
 
    free(V);
    return res;
}
 
static int compare_density_desc(const void *a, const void *b) {
    const Item *ia = (const Item *)a;
    const Item *ib = (const Item *)b;
    double diff = ib->density - ia->density;
    if (fabs(diff) > 1e-12) {
        return (diff > 0.0) ? 1 : -1;
    }
    if (ib->value != ia->value) {
        return (ib->value > ia->value) ? 1 : -1;
    }
    return (ia->id < ib->id) ? -1 : 1;
}
 
static GreedyResult solve_greedy_partial(const Item *items, int n, int W) {
    GreedyResult res;
    memset(&res, 0, sizeof(res));
    res.valid = true;
 
    if (n <= 0 || W <= 0) {
        return res;
    }
 
    for (int i = 0; i < n; i++) {
        res.sorted_items[i] = items[i];
        res.sorted_items[i].density = (double)items[i].value / (double)items[i].size;
    }
 
    qsort(res.sorted_items, (size_t)n, sizeof(Item), compare_density_desc);
 
    double total_weight = 0.0;
    double total_benefit = 0.0;
    int used = 0;
 
    for (int i = 0; i < n; i++) {
        if (total_weight >= (double)W - 1e-12) {
            break;
        }
        Item it = res.sorted_items[i];
        if (total_weight + (double)it.size <= (double)W + 1e-12) {
            res.fractions[i] = 1.0;
            total_weight += (double)it.size;
            total_benefit += (double)it.value;
            used++;
        } else {
            double rem = (double)W - total_weight;
            res.fractions[i] = rem / (double)it.size;
            total_weight += rem;
            total_benefit += rem * it.density;
            used++;
            break;
        }
    }
 
    res.total_weight = total_weight;
    res.total_benefit = total_benefit;
    res.items_used = used;
    res.memory_bytes = (size_t)n * sizeof(Item);
 
    return res;
}
 
static int gcd_int(int a, int b) {
    while (b != 0) {
        int t = a % b;
        a = b;
        b = t;
    }
    return a;
}
 
static void print_greedy_given(const Item *items, int n, int W) {
    const int per_block = 7;
    printf("\n  " UI_BOLD "Max weight = %d" UI_RESET "\n", W);
    for (int start = 0; start < n; start += per_block) {
        int end = (start + per_block < n) ? start + per_block : n;
        printf("\n  %-14s:", "Item");
        for (int i = start; i < end; i++) printf(" %7d", items[i].id);
        printf("\n  %-14s:", "Value");
        for (int i = start; i < end; i++) printf(" %7d", items[i].value);
        printf("\n  %-14s:", "Weight");
        for (int i = start; i < end; i++) printf(" %7d", items[i].size);
        printf("\n  %-14s:", "Density (v/w)");
        for (int i = start; i < end; i++) printf(" %7.2f", items[i].density);
        printf("\n");
    }
}
 
static void print_greedy_table(const GreedyResult *res, int n, int W) {
    const char *line = UI_BORDER "  +--------+--------------------+----------+------------------------+\n" UI_RESET;
    int remaining = W;
 
    printf("\n%s", line);
    printf(UI_BORDER "  |" UI_RESET " " UI_BOLD "%-6s" UI_RESET " " UI_BORDER "|" UI_RESET " "
           UI_BOLD "%-18s" UI_RESET " " UI_BORDER "|" UI_RESET " "
           UI_BOLD "%-8s" UI_RESET " " UI_BORDER "|" UI_RESET " "
           UI_BOLD "%-22s" UI_RESET " " UI_BORDER "|\n" UI_RESET,
           "Item", "Value", "Weight", "Remaining weight");
    printf("%s", line);
 
    for (int i = 0; i < n && res->fractions[i] > 0.0; i++) {
        Item it = res->sorted_items[i];
        int used = (it.size <= remaining) ? it.size : remaining;
        char value_text[64];
        char remain_text[64];
 
        if (used == it.size) {
            snprintf(value_text, sizeof(value_text), "%d", it.value);
        } else {
            int g = gcd_int(used, it.size);
            snprintf(value_text, sizeof(value_text), "%d x %d/%d = %.2f",
                     it.value, used / g, it.size / g, it.value * res->fractions[i]);
        }
        snprintf(remain_text, sizeof(remain_text), "%d - %d = %d",
                 remaining, used, remaining - used);
 
        printf(UI_BORDER "  |" UI_RESET " %-6d " UI_BORDER "|" UI_RESET " %-18s "
               UI_BORDER "|" UI_RESET " %-8d " UI_BORDER "|" UI_RESET " %-22s "
               UI_BORDER "|\n" UI_RESET,
               it.id, value_text, used, remain_text);
        remaining -= used;
    }
 
    printf("%s", line);
    printf(UI_BORDER "  |" UI_RESET " %-6s " UI_BORDER "|" UI_RESET " "
           UI_ACCENT "%-18.2f" UI_RESET " " UI_BORDER "|" UI_RESET " %-8d "
           UI_BORDER "|" UI_RESET " %-22s " UI_BORDER "|\n" UI_RESET,
           "Total", res->total_benefit, W - remaining, "");
    printf("%s", line);
}
 
static void show_greedy(const Item *items, int n, int W, const char *menu_name) {
    GreedyResult res = solve_greedy_partial(items, n, W);
 
    if (n <= 0 || W <= 0) {
        print_page_header("GREEDY PARTIAL KNAPSACK");
        inspect_cart_edge_cases(items, n, W);
        printf("\n  Trivial base case (n=%d, W=%d): Maximum Benefit = 0.00.\n", n, W);
        page_nav(0, 1, menu_name);
        return;
    }
 
    int page = 0;
    while (true) {
        if (page == 0) {
            print_page_header("GREEDY KNAPSACK - VALUE DENSITY");
            inspect_cart_edge_cases(items, n, W);
            print_greedy_given(items, n, W);
        } else {
            print_page_header("GREEDY KNAPSACK - CALCULATION TABLE");
            printf("\n  Items are taken from highest density to lowest.  Max weight = %d\n", W);
            print_greedy_table(&res, n, W);
            printf("\n  Maximum value = " UI_ACCENT "%.2f" UI_RESET "\n", res.total_benefit);
        }
 
        Nav nav = page_nav(page, 2, menu_name);
        if (nav == NAV_MENU) return;
        page += (nav == NAV_NEXT) ? 1 : -1;
    }
}
 
static void print_comparison_summary(const Item *items, int n, int capacity,
                                     DPResult dp, GreedyResult gpart) {
    print_page_header("COMPARISON - DP 0-1 VS GREEDY PARTIAL");
    inspect_cart_edge_cases(items, n, capacity);
 
    printf("\n  %-26s " UI_BORDER "|" UI_RESET " %12s " UI_BORDER "|" UI_RESET " %12s " UI_BORDER "|" UI_RESET " %12s\n",
           "Algorithm", "Value/Ben", "Weight", "Memory (B)");
    printf(UI_BORDER "  ---------------------------+--------------+--------------+-------------\n" UI_RESET);
    if (dp.valid) {
        printf("  %-26s " UI_BORDER "|" UI_RESET " %12d " UI_BORDER "|" UI_RESET " %12d " UI_BORDER "|" UI_RESET " %12zu\n",
               "DP 0-1 Knapsack", dp.max_value, dp.total_weight, dp.memory_bytes);
    } else {
        printf("  %-26s " UI_BORDER "|" UI_RESET " %12s " UI_BORDER "|" UI_RESET " %12s " UI_BORDER "|" UI_RESET " %12s\n",
               "DP 0-1 Knapsack", "MEM LIMIT", "-", ">80 MB");
    }
    printf("  %-26s " UI_BORDER "|" UI_RESET " %12.3f " UI_BORDER "|" UI_RESET " %12.3f " UI_BORDER "|" UI_RESET " %12zu\n",
           "Greedy Partial Knapsack", gpart.total_benefit, gpart.total_weight, gpart.memory_bytes);
 
    printf("\n  " UI_BOLD "Value Comparison Chart:" UI_RESET "\n");
    double chart_max = gpart.total_benefit;
    if (dp.valid && (double)dp.max_value > chart_max) chart_max = (double)dp.max_value;
    if (dp.valid) print_bar_row("DP 0-1 Knapsack", (double)dp.max_value, chart_max, 32);
    print_bar_row("Greedy Partial", gpart.total_benefit, chart_max, 32);
}
 
static void print_comparison_analysis(int n, int capacity, DPResult dp, GreedyResult gpart) {
    print_page_header("COMPARISON - ANALYSIS & EXPLANATION");
 
    printf("\n  " UI_BOLD "1. Selected Items" UI_RESET "\n");
    print_rule();
    if (dp.valid) {
        printf("  DP 0-1 (Whole) : ");
        if (dp.selected_count == 0) {
            printf("NONE\n");
        } else {
            printf("{ ");
            for (int i = 0; i < dp.selected_count; i++) {
                printf("i%d%s", dp.selected_ids[i], (i + 1 < dp.selected_count) ? ", " : " ");
            }
            printf("} -> Value = %d, Weight = %d/%d\n", dp.max_value, dp.total_weight, capacity);
        }
    } else {
        printf("  DP 0-1 (Whole) : Skipped (memory limit)\n");
    }
 
    printf("  Greedy Partial : ");
    if (gpart.items_used == 0) {
        printf("NONE\n");
    } else {
        int printed = 0;
        printf("{ ");
        for (int i = 0; i < n; i++) {
            if (gpart.fractions[i] > 0.0) {
                if (printed > 0) printf(", ");
                if (gpart.fractions[i] >= 1.0 - 1e-9) {
                    printf("i%d(100%%)", gpart.sorted_items[i].id);
                } else {
                    printf("i%d(%.1f%%)", gpart.sorted_items[i].id, gpart.fractions[i] * 100.0);
                }
                printed++;
            }
        }
        printf(" } -> Benefit = %.2f, Weight = %.2f/%d\n",
               gpart.total_benefit, gpart.total_weight, capacity);
    }
 
    printf("\n  " UI_BOLD "2. Why They Differ" UI_RESET "\n");
    print_rule();
    if (dp.valid) {
        double gain = gpart.total_benefit - (double)dp.max_value;
        if (gain > 1e-6) {
            printf("  * Greedy Partial gets +%.2f more (%.2f vs %d) by splitting the last\n",
                   gain, gpart.total_benefit, dp.max_value);
            printf("    item by highest density (v/w) to fill leftover capacity.\n");
        } else {
            printf("  * Both reach %d because whole items fit without needing a split.\n",
                   dp.max_value);
        }
        printf("  * DP 0-1 only takes whole items, finding the exact best combo (%d).\n",
               dp.max_value);
    } else {
        printf("  * DP 0-1 hit the memory cap for S = %d; Greedy Partial still ran.\n", capacity);
    }
 
    printf("\n  " UI_BOLD "3. Complexity & When to Use" UI_RESET "\n");
    print_rule();
    printf("  * DP 0-1         : O(n*S) time & space [%zu B] -> Use for whole items.\n",
           dp.memory_bytes);
    printf("  * Greedy Partial : O(n log n) time, O(n) space [%zu B] -> Use for split items.\n",
           gpart.memory_bytes);
}
 
static void run_comparison_mode(const Item *items, int n, int capacity, const char *menu_name) {
    DPResult dp = solve_dp_01(items, n, capacity, false);
    GreedyResult gpart = solve_greedy_partial(items, n, capacity);
 
    int page = 0;
    while (true) {
        if (page == 0) print_comparison_summary(items, n, capacity, dp, gpart);
        else print_comparison_analysis(n, capacity, dp, gpart);
 
        Nav nav = page_nav(page, 2, menu_name);
        if (nav == NAV_MENU) return;
        page += (nav == NAV_NEXT) ? 1 : -1;
    }
}
 
static bool enter_custom_cart(Item *items, int *n, int *cap, char *title) {
    Item draft[MAX_ITEMS];
 
    printf("\n  " UI_DIM "(Type B at any prompt to go back without saving)" UI_RESET "\n\n");
    int count = read_int_prompt("  Number of items (0 to 100): ", 0, MAX_ITEMS, true);
    if (count == INPUT_BACK) return false;
    int limit = read_int_prompt("  Cart capacity limit S/W (0 to 10000): ", 0, 10000, true);
    if (limit == INPUT_BACK) return false;
 
    for (int i = 0; i < count; i++) {
        draft[i].id = i + 1;
        printf("\n  Item #%d:\n", i + 1);
        printf("    Name (leave blank for default): ");
        fflush(stdout);
        char name_buf[MAX_NAME_LEN];
        if (!read_line(name_buf, sizeof(name_buf)) || name_buf[0] == '\0') {
            snprintf(draft[i].name, MAX_NAME_LEN, "Item_%d", i + 1);
        } else if (strcmp(name_buf, "b") == 0 || strcmp(name_buf, "B") == 0) {
            return false;
        } else {
            snprintf(draft[i].name, MAX_NAME_LEN, "%s", name_buf);
        }
        draft[i].size = read_int_prompt("    Size / Weight (1 to 10000): ", 1, 10000, true);
        if (draft[i].size == INPUT_BACK) return false;
        draft[i].value = read_int_prompt("    Value / Benefit (0 to 100000): ", 0, 100000, true);
        if (draft[i].value == INPUT_BACK) return false;
        draft[i].density = (double)draft[i].value / (double)draft[i].size;
    }
 
    memcpy(items, draft, (size_t)count * sizeof(Item));
    *n = count;
    *cap = limit;
    strcpy(title, "My Shopping Cart");
    return true;
}
 
static void run_method(int method, const Item *cart, int n, int capacity, const char *menu_name) {
    if (method == 1) {
        solve_dp_01(cart, n, capacity, true);
        page_nav(0, 1, menu_name);
    } else if (method == 2) {
        show_greedy(cart, n, capacity, menu_name);
    } else {
        run_comparison_mode(cart, n, capacity, menu_name);
    }
}
 
static bool page_custom_cart(Item *cart, int *n, int *capacity, char *scenario) {
    static const char *const options[] = {
        "DP 0-1 Knapsack",
        "Greedy Partial Knapsack",
        "Comparison Mode"
    };
 
    print_page_header("ENTER YOUR SHOPPING CART");
    if (!enter_custom_cart(cart, n, capacity, scenario)) return false;
 
    while (true) {
        print_page_header("YOUR SHOPPING CART");
        print_cart_items(cart, *n, *capacity, scenario);
        inspect_cart_edge_cases(cart, *n, *capacity);
        printf("\n");
        print_menu_box("CHOOSE A METHOD", options, 3, "Back to Main Menu");
 
        int sub = read_int_prompt("  Select (0-3, B = back): ", 0, 3, true);
        if (sub == 0 || sub == INPUT_BACK) break;
        run_method(sub, cart, *n, *capacity, "Cart Menu");
    }
    return true;
}
 
/* ---------------- File Section: Save / Load ---------------- */
 
static bool save_cart_to_file(const Item *items, int n, int capacity, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return false;
 
    int w = 9; /* width of the "Item Name" column */
    for (int i = 0; i < n; i++) {
        int len = (int)strlen(items[i].name);
        if (len > w) w = len;
    }
 
    fprintf(f, "%s\n", CART_FILE_HEADER);
    fprintf(f, "Maximum capacity : %d\n", capacity);
    fprintf(f, "Number of items  : %d\n\n", n);
    fprintf(f, "%-*s  %10s  %10s\n", w, "Item Name", "Size", "Profit");
    for (int i = 0; i < w + 24; i++) fputc('-', f);
    fputc('\n', f);
    for (int i = 0; i < n; i++) {
        fprintf(f, "%-*s  %10d  %10d\n", w, items[i].name, items[i].size, items[i].value);
    }
    return fclose(f) == 0;
}
 
/* Splits "<name> <size> <value>" from the right, so names may contain spaces. */
static bool parse_item_row(char *line, char *name, size_t name_size, int *size, int *value) {
    char *end = line + strlen(line);
    char *tok[2];
    for (int t = 1; t >= 0; t--) {
        while (end > line && isspace((unsigned char)end[-1])) end--;
        char *start = end;
        while (start > line && !isspace((unsigned char)start[-1])) start--;
        if (start == end) return false;
        tok[t] = start;
        char saved = *end;
        *end = '\0';
        char *endp = NULL;
        long v = strtol(start, &endp, 10);
        bool ok = (*endp == '\0');
        *end = saved;
        if (!ok) return false;
        if (t == 1) *value = (int)v; else *size = (int)v;
        end = start;
    }
    while (end > line && isspace((unsigned char)end[-1])) end--;
    *end = '\0';
    while (isspace((unsigned char)*line)) line++;
    snprintf(name, name_size, "%s", line);
    (void)tok;
    return true;
}
 
/* Loads into temporary storage first; the current cart is only replaced if the whole file is valid. */
static bool load_cart_from_file(Item *items, int *n, int *capacity, const char *path,
                                char *err, size_t err_size) {
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(err, err_size, "Cannot open '%s'.", path);
        return false;
    }
 
    char line[256];
    Item draft[MAX_ITEMS];
    int cap = -1, expected = -1, count = 0;
 
    if (!fgets(line, sizeof(line), f)) {
        snprintf(err, err_size, "File is empty.");
        fclose(f);
        return false;
    }
    trim_newline(line);
    if (strcmp(line, CART_FILE_HEADER) != 0) {
        snprintf(err, err_size, "Not a shopping cart file (bad header).");
        fclose(f);
        return false;
    }
 
    while (fgets(line, sizeof(line), f)) {
        trim_newline(line);
        char *p = line;
        while (isspace((unsigned char)*p)) p++;
        if (*p == '\0' || *p == '-' || strncmp(p, "Item Name", 9) == 0) continue;
 
        if (strncmp(p, "Maximum capacity", 16) == 0 || strncmp(p, "Number of items", 15) == 0) {
            bool is_cap = (p[0] == 'M');
            char *colon = strchr(p, ':');
            int v = 0;
            if (!colon || sscanf(colon + 1, "%d", &v) != 1) {
                snprintf(err, err_size, "Invalid '%s' line.", is_cap ? "Maximum capacity" : "Number of items");
                fclose(f);
                return false;
            }
            if (is_cap) cap = v; else expected = v;
            continue;
        }
 
        int size = 0, value = 0;
        if (count >= MAX_ITEMS) {
            snprintf(err, err_size, "Too many items (maximum is %d).", MAX_ITEMS);
            fclose(f);
            return false;
        }
        if (!parse_item_row(p, draft[count].name, MAX_NAME_LEN, &size, &value) ||
            size < 1 || size > 10000 || value < 0 || value > 100000) {
            snprintf(err, err_size, "Invalid data for item %d.", count + 1);
            fclose(f);
            return false;
        }
        draft[count].id = count + 1;
        if (draft[count].name[0] == '\0') snprintf(draft[count].name, MAX_NAME_LEN, "Item_%d", count + 1);
        draft[count].size = size;
        draft[count].value = value;
        draft[count].density = (double)value / (double)size;
        count++;
    }
    fclose(f);
 
    if (cap < 0 || cap > 10000) {
        snprintf(err, err_size, "Missing or invalid 'Maximum capacity' line.");
        return false;
    }
    if (expected >= 0 && expected != count) {
        snprintf(err, err_size, "File says %d items but contains %d.", expected, count);
        return false;
    }
 
    memcpy(items, draft, (size_t)count * sizeof(Item));
    *n = count;
    *capacity = cap;
    return true;
}
 
/* Asks for a file name. Returns false if the user typed B (cancel). */
static bool prompt_file_name(const char *action, char *path, size_t size) {
    printf("\n  " UI_DIM "(Press Enter for default '%s', or type B to cancel)" UI_RESET "\n", DEFAULT_CART_FILE);
    printf("  File name to %s: ", action);
    fflush(stdout);
    if (!read_line(path, size)) return false;
    char *p = path;
    while (isspace((unsigned char)*p)) p++;
    if (p != path) memmove(path, p, strlen(p) + 1);
    size_t len = strlen(path);
    while (len > 0 && isspace((unsigned char)path[len - 1])) path[--len] = '\0';
    if (strcmp(path, "b") == 0 || strcmp(path, "B") == 0) return false;
    if (path[0] == '\0') snprintf(path, size, "%s", DEFAULT_CART_FILE);
    return true;
}
 
/* Returns true if a cart was loaded. */
static bool page_file_section(Item *cart, int *n, int *capacity, char *scenario, bool has_cart) {
    static const char *const options[] = {
        "Save cart to file",
        "Load cart from file"
    };
    char message[300] = "";
    bool loaded = false;
 
    while (true) {
        print_page_header("FILE SECTION");
        if (has_cart || loaded) {
            print_cart_items(cart, *n, *capacity, scenario);
        } else {
            printf("\n  " UI_DIM "(No cart in memory yet)" UI_RESET "\n");
        }
        printf("\n");
        print_menu_box("SAVE / LOAD", options, 2, "Back to Main Menu");
        if (message[0]) {
            printf("  %s\n", message);
            message[0] = '\0';
        }
 
        int sub = read_int_prompt("  Select (0-2, B = back): ", 0, 2, true);
        if (sub == 0 || sub == INPUT_BACK) break;
 
        char path[256];
        if (sub == 1) {
            if (!(has_cart || loaded)) {
                snprintf(message, sizeof(message), UI_WARN "[!]" UI_RESET " Nothing to save. Enter or load a cart first.");
                continue;
            }
            if (!prompt_file_name("save to", path, sizeof(path))) continue;
            FILE *test = fopen(path, "r");
            if (test) {
                fclose(test);
                char ans[16];
                printf("  " UI_WARN "[!]" UI_RESET " '%s' already exists. Overwrite? (y/N): ", path);
                fflush(stdout);
                if (!read_line(ans, sizeof(ans)) || (strcmp(ans, "y") != 0 && strcmp(ans, "Y") != 0)) {
                    snprintf(message, sizeof(message), "Save cancelled.");
                    continue;
                }
            }
            if (save_cart_to_file(cart, *n, *capacity, path)) {
                snprintf(message, sizeof(message), UI_OK "[OK]" UI_RESET " Saved %d item(s) to '%s'.", *n, path);
            } else {
                snprintf(message, sizeof(message), UI_WARN "[!]" UI_RESET " Could not write '%s'.", path);
            }
        } else {
            if (!prompt_file_name("load from", path, sizeof(path))) continue;
            char err[160];
            if (load_cart_from_file(cart, n, capacity, path, err, sizeof(err))) {
                strcpy(scenario, "Loaded Cart");
                loaded = true;
                snprintf(message, sizeof(message), UI_OK "[OK]" UI_RESET " Loaded %d item(s) from '%s'.", *n, path);
            } else {
                snprintf(message, sizeof(message), UI_WARN "[!]" UI_RESET " %s", err);
            }
        }
    }
    return loaded;
}
 
static bool clear_cart(int *n, int *capacity, char *scenario) {
    char buf[16];
    printf("  " UI_WARN "[!]" UI_RESET " Delete all items from the cart? (y/N): ");
    fflush(stdout);
    if (!read_line(buf, sizeof(buf))) return false;
    if (strcmp(buf, "y") != 0 && strcmp(buf, "Y") != 0) return false;
 
    *n = 0;
    *capacity = 0;
    scenario[0] = '\0';
    return true;
}
 
int main(void) {
    enable_console_colors();
 
    static const char *const options[] = {
        "Enter Shopping Cart",
        "Solve: DP 0-1 Knapsack",
        "Solve: Greedy Partial Knapsack",
        "Comparison Mode",
        "Save to File ",
        "Clear Shopping Cart"
    };
    Item cart[MAX_ITEMS];
    int n = 0;
    int capacity = 0;
    char scenario[80] = "";
    bool has_cart = false;
    const char *notice = NULL;
 
    while (true) {
        print_page_header("SHOPPING CART OPTIMIZER");
 
        if (has_cart) {
            print_cart_items(cart, n, capacity, scenario);
        }
        printf("\n");
        print_menu_box("MAIN MENU", options, 6, "Exit");
        if (notice) {
            printf("  " UI_WARN "[!]" UI_RESET " %s\n", notice);
            notice = NULL;
        }
 
        int choice = read_int_prompt("  Select (0-6): ", 0, 6, false);
 
        if (choice == 0) {
            clear_screen();
            break;
        } else if (choice == 1) {
            if (page_custom_cart(cart, &n, &capacity, scenario)) has_cart = true;
        } else if (choice == 5) {
            if (page_file_section(cart, &n, &capacity, scenario, has_cart)) has_cart = true;
        } else if (!has_cart) {
            notice = "No cart yet. Choose [1] to enter your items first.";
        } else if (choice == 6) {
            if (clear_cart(&n, &capacity, scenario)) {
                has_cart = false;
                notice = "Shopping cart cleared.";
            }
        } else {
            run_method(choice - 1, cart, n, capacity, "Main Menu");
        }
    }
 
    return 0;
}