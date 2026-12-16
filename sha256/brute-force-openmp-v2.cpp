// brute-force-openmp-v2.cpp
//
// Optimized parallel (OpenMP) brute-force SHA-256 search.
// Same parallel decomposition as brute-force-openmp.cpp (static equal blocks,
// one per thread); the optimizations are all in the per-candidate hot loop,
// which runs billions of times. See OPTIMIZATION-NOTES.md for the rationale.
//
// Changes vs v1 (brute-force-openmp.cpp):
//   1. Compare raw 32-byte digests with memcmp instead of building and
//      comparing a 64-char hex std::string every iteration (no per-iteration
//      heap allocation, no hex formatting, early-out byte compare).
//   2. Candidates held as a small int digit array incremented in O(1), instead
//      of a std::string walked with ALPHABET.find() (a linear scan per digit).
//   3. One reusable raw-byte digest buffer per thread; EVP context reused.
//
// Build (Linux):
//   g++ -O3 -march=native -funroll-loops -std=c++17 -fopenmp \
//       brute-force-openmp-v2.cpp -o crack-openmp-v2 -lssl -lcrypto
//
// Run (pin threads to physical cores for best efficiency):
//   OMP_PROC_BIND=close OMP_PLACES=cores ./crack-openmp-v2 <sha256_hex> <N> <threads>

#include <openssl/evp.h>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <omp.h>
#include <string>
#include <vector>

static const char ALPHABET[] = "0123456789"; // 10 digits
static const int BASE = 10;

// Parse a 64-char lowercase hex SHA-256 string into 32 raw bytes.
// Done ONCE in main(), not in the hot loop. Returns false on malformed input.
static bool hex_to_bytes(const std::string& hex, unsigned char out[32]) {
    if (hex.size() != 64) return false;
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    for (int i = 0; i < 32; ++i) {
        int hi = nibble(hex[2 * i]);
        int lo = nibble(hex[2 * i + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<unsigned char>((hi << 4) | lo);
    }
    return true;
}

// Search [0, BASE^N) split into equal contiguous blocks, one per thread.
// Each thread walks its block with an O(1) digit-array odometer and compares
// raw digests, never allocating or formatting hex inside the loop.
bool brute_force_parallel(const unsigned char target[32], int N, int num_threads,
                          std::string& found) {
    unsigned long long total = 1;
    for (int i = 0; i < N; ++i) total *= static_cast<unsigned long long>(BASE);

    std::atomic<bool> found_flag{false};
    std::string local_found;
    static constexpr long long CHECK_INTERVAL = 4096;

    omp_set_num_threads(num_threads);

    #pragma omp parallel
    {
        int tid = omp_get_thread_num();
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
        std::string candidate(N, '0');
        unsigned char digest[32];
        unsigned int digest_len = 0;
        EVP_MD_CTX* ctx = EVP_MD_CTX_new();

        long long since_check = 0;
        for (unsigned long long i = lo; i < hi; ++i) {
            for (int pos = 0; pos < N; ++pos)
                candidate[pos] = static_cast<char>('0' + digits[pos]);

            EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
            EVP_DigestUpdate(ctx, candidate.data(), candidate.size());
            EVP_DigestFinal_ex(ctx, digest, &digest_len);

            if (memcmp(digest, target, 32) == 0) {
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
    if (argc != 4) {
        std::cerr << "Usage: " << argv[0] << " <sha256_hex> <N> <num_threads>\n";
        return 1;
    }

    std::string target_hash = argv[1];
    int N = std::stoi(argv[2]);
    int num_threads = std::stoi(argv[3]);

    if (N <= 0)           { std::cerr << "N must be positive.\n"; return 1; }
    if (num_threads <= 0) { std::cerr << "num_threads must be positive.\n"; return 1; }
    if (N > 19)           { std::cerr << "N too large (max 19, 64-bit index).\n"; return 1; }

    for (auto& c : target_hash) c = static_cast<char>(tolower(c));

    unsigned char target[32];
    if (!hex_to_bytes(target_hash, target)) {
        std::cerr << "Invalid SHA-256 hex (need 64 hex chars).\n";
        return 1;
    }

    unsigned long long total = 1;
    for (int i = 0; i < N; ++i) total *= static_cast<unsigned long long>(BASE);

    std::cout << "Searching length " << N << " (" << total << " combinations) "
              << "using " << num_threads << " thread(s)...\n";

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
