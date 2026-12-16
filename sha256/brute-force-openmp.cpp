// brute_force_sha256.cpp
//
// Parallel (OpenMP) brute-force SHA-256 password cracker.
// Input: a SHA-256 hash (hex string) of an unknown password, N (the exact
//        known length of that password), and the number of threads to use.
// Output: the plaintext password, if found, by trying all combinations
//         of digits (0-9) of length exactly N, split across threads.
//
// Build (Linux):
//   g++ -O2 -std=c++17 -fopenmp main.cpp -o crack -lssl -lcrypto
//
// Build (macOS, with OpenSSL + libomp from Homebrew):
//   brew install openssl@3 libomp
//   g++ -O2 -std=c++17 -Xpreprocessor -fopenmp main.cpp -o crack \
//       -I$(brew --prefix openssl@3)/include -I$(brew --prefix libomp)/include \
//       -L$(brew --prefix openssl@3)/lib -L$(brew --prefix libomp)/lib \
//       -lssl -lcrypto -lomp
//
// Run:
//   ./crack <sha256_hex> <N> <num_threads>
//   e.g. ./crack 03ac674216f3e15c761ee1a5e255f067953623c8b388b4459e13f978d7c846f 4 8
//   (that hash is sha256("1234"), a 4-digit PIN, searched with 8 threads)

#include <openssl/evp.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <omp.h>
#include <string>
#include <vector>

static const std::string ALPHABET = "0123456789"; // 10 characters
static const int BASE = static_cast<int>(ALPHABET.size()); // 10

// Compute the SHA-256 hash of `input` and return it as a lowercase hex string.
// ctx is passed in and reused across calls so each thread only allocates once.
std::string sha256_hex(EVP_MD_CTX* ctx, const std::string& input) {
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int digest_len = 0;

    EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
    EVP_DigestUpdate(ctx, input.data(), input.size());
    EVP_DigestFinal_ex(ctx, digest, &digest_len);

    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(digest_len * 2);
    for (unsigned int i = 0; i < digest_len; ++i) {
        out.push_back(hex[(digest[i] >> 4) & 0xF]);
        out.push_back(hex[digest[i] & 0xF]);
    }
    return out;
}

// Decode a linear index in [0, BASE^length) into its candidate string,
// treating the index as a mixed-radix (base BASE) number. Only used once
// per thread, to seed its starting candidate — not per iteration.
std::string index_to_candidate(unsigned long long index, int length) {
    std::string candidate(length, ALPHABET[0]);
    for (int pos = length - 1; pos >= 0; --pos) {
        candidate[pos] = ALPHABET[index % BASE];
        index /= BASE;
    }
    return candidate;
}

// Advance `candidate` to the next string in lexicographic order over
// ALPHABET, like an odometer. O(1) amortized — no division needed.
inline void next_candidate(std::string& candidate) {
    for (int pos = static_cast<int>(candidate.size()) - 1; pos >= 0; --pos) {
        size_t cur = ALPHABET.find(candidate[pos]);
        if (cur + 1 < static_cast<size_t>(BASE)) {
            candidate[pos] = ALPHABET[cur + 1];
            return;
        }
        candidate[pos] = ALPHABET[0]; // carry to the next position
    }
}

// How many iterations between checks of the shared "found" flag. Checking
// every single iteration makes every thread pay an atomic load per hash;
// checking every CHECK_INTERVAL iterations amortizes that cost while still
// stopping promptly once a match is found.
static constexpr long long CHECK_INTERVAL = 4096;

// Search the whole length-N space [0, BASE^N), split across `num_threads`
// OpenMP threads. Each thread owns one contiguous, equal-sized block of the
// space (static partitioning) and walks it with the O(1) odometer above,
// instead of decoding an index from scratch on every iteration.
bool brute_force_parallel(const std::string& target_hash, int N, int num_threads,
                           std::string& found) {
    unsigned long long total = 1;
    for (int i = 0; i < N; ++i) total *= static_cast<unsigned long long>(BASE);

    std::atomic<bool> found_flag{false};
    std::string local_found;

    omp_set_num_threads(num_threads);

    #pragma omp parallel
    {
        int tid = omp_get_thread_num();
        int nthreads = omp_get_num_threads();

        // Equal-sized contiguous block per thread: [lo, hi).
        unsigned long long chunk = total / nthreads;
        unsigned long long lo = static_cast<unsigned long long>(tid) * chunk;
        unsigned long long hi = (tid == nthreads - 1) ? total : lo + chunk;

        EVP_MD_CTX* ctx = EVP_MD_CTX_new();
        std::string candidate = index_to_candidate(lo, N); // decode once

        long long since_check = 0;
        for (unsigned long long i = lo; i < hi; ++i) {
            if (sha256_hex(ctx, candidate) == target_hash) {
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

            next_candidate(candidate);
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
        std::cerr << "  N            = exact length of the password to search for\n";
        std::cerr << "  num_threads  = number of CPU threads to spawn\n";
        return 1;
    }

    std::string target_hash = argv[1];
    int N = std::stoi(argv[2]);
    int num_threads = std::stoi(argv[3]);

    if (N <= 0) {
        std::cerr << "N must be a positive integer.\n";
        return 1;
    }
    if (num_threads <= 0) {
        std::cerr << "num_threads must be a positive integer.\n";
        return 1;
    }
    if (N > 19) {
        // 10^19 is within unsigned 64-bit range but 10^20 is not; keep
        // the linear index math safe.
        std::cerr << "N too large (max 19 with this 64-bit index scheme).\n";
        return 1;
    }

    for (auto& c : target_hash) c = static_cast<char>(tolower(c));

    unsigned long long total = 1;
    for (int i = 0; i < N; ++i) total *= static_cast<unsigned long long>(BASE);

    std::cout << "Searching length " << N << " (" << total << " combinations) "
              << "using " << num_threads << " thread(s)...\n";

    auto start = std::chrono::steady_clock::now();

    std::string result;
    bool ok = brute_force_parallel(target_hash, N, num_threads, result);

    auto end = std::chrono::steady_clock::now();
    double secs = std::chrono::duration<double>(end - start).count();

    if (ok) {
        std::cout << "FOUND: " << result << "  (in " << secs << "s)\n";
        return 0;
    }

    std::cout << "Not found at length " << N << ".  (in " << secs << "s)\n";
    return 1;
}
