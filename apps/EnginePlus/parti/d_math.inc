int limita(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
int assoluto(int v) { return v < 0 ? -v : v; }

// integer square root without divisions (ARMv7-A has no divide instruction and the helpers of the compiler are
// not in the HMI: every division in this file is by a constant)
int radice(u32 v) {
    u32 r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1;
        b >>= 2;
    }
    return (int)r;
}
