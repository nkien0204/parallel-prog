// brute-force-md5-openmp.cpp
//
// Parallel (OpenMP) brute-force MD5 password recovery.
//
//   Alphabet : 26 lowercase letters + 10 digits  = 36 symbols  (BASE = 36)
//   Default  : length N = 5  ->  36^5 = 60,466,176 candidates
//
// Given an MD5 hash (32 hex chars), the program tries every string of length N
// over the alphabet, MD5-hashes each one, and reports the first match.
//
// Parallel decomposition:
//   The search space [0, 36^N) is split into `num_threads` equal, contiguous
//   blocks, one per thread (static decomposition). Each thread walks its block
//   with an O(1) "odometer" over a small digit array and compares the raw
//   16-byte MD5 digest with memcmp -- no per-iteration heap allocation, no hex
//   formatting. An atomic flag lets threads stop early once any one of them
//   finds the password.
//
// Why this is good for a speedup/efficiency study:
//   The work is embarrassingly parallel and almost perfectly load-balanced
//   (each thread gets the same number of candidates), so with p threads you
//   expect speedup ~ p and efficiency ~ 1, limited mainly by memory bandwidth,
//   turbo/thermal scaling, and hyper-threading once p exceeds physical cores.
//
// Build (Ubuntu VM):
//   g++ -O3 -march=native -funroll-loops -std=c++17 -fopenmp \
//       brute-force-md5-openmp.cpp -o crack-md5 -lssl -lcrypto
//   (or just: bash build-md5.sh)
//
// Run (pin threads to physical cores for a steadier efficiency curve):
//   OMP_PROC_BIND=close OMP_PLACES=cores ./crack-md5 <md5_hex> <N> <threads>
//
// Note: the file also compiles WITHOUT -fopenmp (e.g. plain Apple clang). In
// that case the #ifdef _OPENMP guards disable the pragmas and it runs serially
// on a single thread -- handy for correctness testing on a dev machine.

#include <openssl/evp.h>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#ifdef _OPENMP
#include <omp.h>
#else
// Fallbacks so the same source compiles and runs (serially) with no OpenMP.
static inline int  omp_get_thread_num()  { return 0; }
static inline int  omp_get_num_threads() { return 1; }
static inline void omp_set_num_threads(int) {}
#endif

// 26 lowercase letters + 10 digits = 36 symbols.
static const char ALPHABET[] = "abcdefghijklmnopqrstuvwxyz0123456789";
static const int  BASE = 36;

// Parse a 32-char lowercase hex MD5 string into 16 raw bytes.
// Done ONCE in main(), never in the hot loop. Returns false on malformed input.
static bool hex_to_bytes(const std::string& hex, unsigned char out[16]) {
    if (hex.size() != 32) return false;
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    for (int i = 0; i < 16; ++i) {
        int hi = nibble(hex[2 * i]);
        int lo = nibble(hex[2 * i + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<unsigned char>((hi << 4) | lo);
    }
    return true;
}

// Search [0, 36^N) split into equal contiguous blocks, one per thread.
// Each thread walks its block with an O(1) digit-array odometer and compares
// raw 16-byte MD5 digests, never allocating or formatting hex inside the loop.
bool brute_force_parallel(const unsigned char target[16], int N, int num_threads,
                          std::string& found) {
    unsigned long long total = 1;
    for (int i = 0; i < N; ++i) total *= static_cast<unsigned long long>(BASE);

    std::atomic<bool> found_flag{false};
    std::string local_found;
    static constexpr long long CHECK_INTERVAL = 4096;

    omp_set_num_threads(num_threads);

    #pragma omp parallel
    {
        int tid      = omp_get_thread_num();
        int nthreads = omp_get_num_threads();

        unsigned long long chunk = total / nthreads;
        unsigned long long lo = static_cast<unsigned long long>(tid) * chunk;
        unsigned long long hi = (tid == nthreads - 1) ? total : lo + chunk;

        // Seed this thread's starting digit array from its linear start index.
        std::vector<int> digits(N, 0);
        {
            unsigned long long x = lo;
            for (int pos = N - 1; pos >= 0; --pos) { digits[pos] = x % BASE; x /= BASE; }
        }

        // Reusable buffers: no allocation inside the loop.
        std::string candidate(N, ALPHABET[0]);
        unsigned char digest[EVP_MAX_MD_SIZE];
        unsigned int  digest_len = 0;
        EVP_MD_CTX*   ctx = EVP_MD_CTX_new();

        long long since_check = 0;
        for (unsigned long long i = lo; i < hi; ++i) {
            for (int pos = 0; pos < N; ++pos)
                candidate[pos] = ALPHABET[digits[pos]];

            EVP_DigestInit_ex(ctx, EVP_md5(), nullptr);
            EVP_DigestUpdate(ctx, candidate.data(), candidate.size());
            EVP_DigestFinal_ex(ctx, digest, &digest_len);

            if (memcmp(digest, target, 16) == 0) {
                bool expected = false;
                if (found_flag.compare_exchange_strong(expected, true)) {
                    #pragma omp critical
                    { local_found = candidate; }
                }
                break;
            }

            if (++since_check >= CHECK_INTERVAL) {
                since_check = 0;
                if (found_flag.load(std::memory_order_relaxed)) break;
            }

            // O(1) odometer increment on the digit array.
            int pos = N - 1;
            while (pos >= 0) {
                if (++digits[pos] < BASE) break;
                digits[pos] = 0;
                --pos;
            }
        }

        EVP_MD_CTX_free(ctx);
    }

    if (found_flag.load()) {
        found = local_found;
        return true;
    }
    return false;
}

int main(int argc, char** argv) {
    if (argc < 2 || argc > 4) {
        std::cerr << "Usage: " << argv[0] << " <md5_hex> [N=5] [num_threads=max]\n";
        return 2;
    }

    std::string target_hash = argv[1];
    int N           = (argc >= 3) ? std::stoi(argv[2]) : 5;
#ifdef _OPENMP
    int num_threads = (argc >= 4) ? std::stoi(argv[3]) : omp_get_max_threads();
#else
    int num_threads = (argc >= 4) ? std::stoi(argv[3]) : 1;
#endif

    if (N <= 0)           { std::cerr << "N must be positive.\n"; return 2; }
    if (num_threads <= 0) { std::cerr << "num_threads must be positive.\n"; return 2; }
    if (N > 12)           { std::cerr << "N too large (36^N overflows for N>12).\n"; return 2; }

    for (auto& c : target_hash) c = static_cast<char>(std::tolower((unsigned char)c));

    unsigned char target[16];
    if (!hex_to_bytes(target_hash, target)) {
        std::cerr << "Invalid MD5 hex (need exactly 32 hex chars).\n";
        return 2;
    }

    unsigned long long total = 1;
    for (int i = 0; i < N; ++i) total *= static_cast<unsigned long long>(BASE);

    std::cout << "Searching length " << N << " (" << total << " combinations) "
              << "over [a-z0-9] using " << num_threads << " thread(s)...\n";

    auto start = std::chrono::steady_clock::now();
    std::string result;
    bool ok = brute_force_parallel(target, N, num_threads, result);
    auto end = std::chrono::steady_clock::now();
    double secs = std::chrono::duration<double>(end - start).count();

    if (ok) {
        std::cout << "FOUND: " << result << "  (in " << secs << "s)\n";
        return 0;
    }
    std::cout << "Not found at length " << N << ".  (in " << secs << "s)\n";
    return 1;
}
