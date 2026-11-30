// Runs every RowOp on random inputs through gem5 (functional result =
// AbstractMemory::perform_rowop) and prints inputs and results.
// check_semantics.py runs the matching Ambit microprogram on the same inputs
// and compares element by element.
//
// Output format, per case:
//   CASE <op> <n>
//   A <hex bytes>   (src1)
//   B <hex bytes>   (src2)
//   M <hex bytes>   (mask, ifelse only)
//   D <hex bytes>   (result)
// Element i of an array = bits [i*n, (i+1)*n) of the little-endian byte string.

#include "cim_core.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>

using namespace cim_core;

static const size_t E = 64;                // elements per array
static const size_t MAX_BYTES = E * 64 / 8;

static std::mt19937_64 rng(12345);

static uint64_t
get_elem(const uint8_t* arr, size_t i, size_t n)
{
    uint64_t v = 0;
    for (size_t b = 0; b < n; ++b) {
        size_t bit = i * n + b;
        v |= uint64_t((arr[bit / 8] >> (bit % 8)) & 1) << b;
    }
    return v;
}

static void
set_elem(uint8_t* arr, size_t i, size_t n, uint64_t v)
{
    for (size_t b = 0; b < n; ++b) {
        size_t bit = i * n + b;
        arr[bit / 8] &= ~(1u << (bit % 8));
        arr[bit / 8] |= ((v >> b) & 1) << (bit % 8);
    }
}

static void
fill_random(uint8_t* arr, size_t bytes)
{
    for (size_t i = 0; i < bytes; ++i)
        arr[i] = rng() & 0xff;
}

static void
print_arr(char tag, const uint8_t* arr, size_t bytes)
{
    std::printf("%c ", tag);
    for (size_t i = 0; i < bytes; ++i)
        std::printf("%02x", arr[i]);
    std::printf("\n");
}

int
main()
{
    auto* a = static_cast<uint8_t*>(cim_malloc(MAX_BYTES, 0));
    auto* b = static_cast<uint8_t*>(cim_malloc(MAX_BYTES, 0));
    auto* m = static_cast<uint8_t*>(cim_malloc(MAX_BYTES, 0));
    auto* d = static_cast<uint8_t*>(cim_malloc(MAX_BYTES, 0));
    if (!a || !b || !m || !d) {
        std::printf("ERROR: cim_malloc failed\n");
        return 1;
    }

    const char* ops[] = {"and", "or", "xor", "not", "add", "sub", "mul",
                         "div", "min", "max", "eq", "gt", "ge", "ifelse",
                         "ifelse_rawmask", "bitcount", "abs"};
    const size_t widths[] = {4, 8, 16, 32, 64};

    for (const char* op : ops) {
        for (size_t n : widths) {
            const size_t bytes = E * n / 8;
            const uint64_t all = n == 64 ? ~0ULL : (1ULL << n) - 1;
            const uint64_t smin = 1ULL << (n - 1);

            fill_random(a, bytes);
            fill_random(b, bytes);
            fill_random(m, bytes);
            std::memset(d, 0, bytes);

            for (size_t i = 0; i < E; ++i) {
                // ties, so eq/ge/min/max see equal pairs
                if (i % 7 == 0)
                    set_elem(b, i, n, get_elem(a, i, n));
                // ifelse: canonical mask = all-ones or all-zeros per element
                if (!std::strcmp(op, "ifelse"))
                    set_elem(m, i, n, (rng() & 1) ? all : 0);
                if (!std::strcmp(op, "div")) {
                    // no division by zero, no INT_MIN / -1 (traps on host)
                    uint64_t bv = get_elem(b, i, n);
                    if (bv == 0 || (bv == all && get_elem(a, i, n) == smin))
                        set_elem(b, i, n, 1);
                }
            }

            const size_t s = E;
            if (!std::strcmp(op, "and")) rowand(d, a, b, s, n);
            else if (!std::strcmp(op, "or")) rowor(d, a, b, s, n);
            else if (!std::strcmp(op, "xor")) rowxor(d, a, b, s, n);
            else if (!std::strcmp(op, "not")) rownot(d, a, s, n);
            else if (!std::strcmp(op, "add")) rowadd(d, a, b, s, n);
            else if (!std::strcmp(op, "sub")) rowsub(d, a, b, s, n);
            else if (!std::strcmp(op, "mul")) rowmult(d, a, b, s, n);
            else if (!std::strcmp(op, "div")) rowdiv(d, a, b, s, n);
            else if (!std::strcmp(op, "min")) rowmin(d, a, b, s, n);
            else if (!std::strcmp(op, "max")) rowmax(d, a, b, s, n);
            else if (!std::strcmp(op, "eq")) rowequal(d, a, b, s, n);
            else if (!std::strcmp(op, "gt")) rowgreater(d, a, b, s, n);
            else if (!std::strcmp(op, "ge")) rowgreater_equal(d, a, b, s, n);
            else if (!std::strncmp(op, "ifelse", 6)) rowif_else(d, a, b, m, s, n);
            else if (!std::strcmp(op, "bitcount")) rowbitcount(d, a, b, s, n);
            else if (!std::strcmp(op, "abs")) rowabs(d, a, s, n);

            std::printf("CASE %s %zu\n", op, n);
            print_arr('A', a, bytes);
            print_arr('B', b, bytes);
            print_arr('M', m, bytes);
            print_arr('D', d, bytes);
        }
    }
    std::printf("DONE\n");
    return 0;
}
