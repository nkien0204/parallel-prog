// brute_force_sha256.cpp
//
// Simple sequential brute-force SHA-256 password cracker.
// Input: a SHA-256 hash (hex string) of an unknown password, and N,
//        the exact known length of that password.
// Output: the plaintext password, if found, by trying all combinations
//         of a-z, A-Z, 0-9 of length exactly N.
//
// Build (macOS, with OpenSSL from Homebrew):
//   brew install openssl@3
//   g++ -O2 -std=c++17 brute_force_sha256.cpp -o crack \
//       -I$(brew --prefix openssl@3)/include \
//       -L$(brew --prefix openssl@3)/lib -lssl -lcrypto
//
// Run:
//   ./crack <sha256_hex> <N>
//   e.g. ./crack 8d969eef6ecad3c29a3a629280e686cf0c3f5d5a86aff3ca12020c923adc6c9 4
//   (that hash is sha256("1234"), a 4-character password)

#include <openssl/evp.h>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

static const std::string ALPHABET =
    "abcdefghijklmnopqrstuvwxyz"
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "0123456789";

// Compute the SHA-256 hash of `input` and return it as a lowercase hex string.
std::string sha256_hex(const std::string& input) {
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int digest_len = 0;

    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
    EVP_DigestUpdate(ctx, input.data(), input.size());
    EVP_DigestFinal_ex(ctx, digest, &digest_len);
    EVP_MD_CTX_free(ctx);

    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(digest_len * 2);
    for (unsigned int i = 0; i < digest_len; ++i) {
        out.push_back(hex[(digest[i] >> 4) & 0xF]);
        out.push_back(hex[digest[i] & 0xF]);
    }
    return out;
}

// Try every string of a given exact length over ALPHABET.
// Returns true and fills `found` if a match for target_hash is located.
bool brute_force_length(const std::string& target_hash, int length, std::string& found) {
    const int base = static_cast<int>(ALPHABET.size());
    std::vector<int> idx(length, 0);
    std::string candidate(length, ALPHABET[0]);

    while (true) {
        if (sha256_hex(candidate) == target_hash) {
            found = candidate;
            return true;
        }

        // Increment candidate like an odometer in base `base`.
        int pos = length - 1;
        while (pos >= 0) {
            idx[pos]++;
            if (idx[pos] < base) {
                candidate[pos] = ALPHABET[idx[pos]];
                break;
            }
            idx[pos] = 0;
            candidate[pos] = ALPHABET[0];
            pos--;
        }
        if (pos < 0) break; // overflowed past the last candidate of this length
    }
    return false;
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: " << argv[0] << " <sha256_hex> <N>\n";
        std::cerr << "  N = exact length of the password to search for\n";
        return 1;
    }

    std::string target_hash = argv[1];
    int N = std::stoi(argv[2]);

    if (N <= 0) {
        std::cerr << "N must be a positive integer.\n";
        return 1;
    }

    for (auto& c : target_hash) c = static_cast<char>(tolower(c));

    auto start = std::chrono::steady_clock::now();

    std::cout << "Searching length " << N << " ("
              << (unsigned long long)std::pow((double)ALPHABET.size(), N)
              << " combinations)...\n";

    std::string result;
    auto end_report = [&](bool ok) {
        auto end = std::chrono::steady_clock::now();
        double secs = std::chrono::duration<double>(end - start).count();
        if (ok) {
            std::cout << "FOUND: " << result << "  (in " << secs << "s)\n";
        } else {
            std::cout << "Not found at length " << N << ".  (in " << secs << "s)\n";
        }
    };

    if (brute_force_length(target_hash, N, result)) {
        end_report(true);
        return 0;
    }

    end_report(false);
    return 1;
}
