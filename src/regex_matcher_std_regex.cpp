#include <cctype>
#include <fstream>
#include <iostream>
#include <regex>
#include <string>
#include <vector>

using namespace std;

string space_del(const string& s) {
    size_t first = 0;
    size_t last = s.size();

    while (first < last && isspace(static_cast<unsigned char>(s[first]))) {
        ++first;
    }
    while (last > first && isspace(static_cast<unsigned char>(s[last - 1]))) {
        --last;
    }

    return s.substr(first, last - first);
}

long long findall(const regex& re, const string& text) {
    long long count = 0;
    sregex_iterator it(text.begin(), text.end(), re);
    sregex_iterator end;
    while (it != end) {
        ++count;
        ++it;
    }
    return count;
}

int main(int argc, char** argv) {
    if (argc != 4) {
        cerr << "regex_matcher_std_regex.exe <regex_file> <text_file> <output_file>\n";
        return 1;
    }

    ifstream regex_file(argv[1]);
    if (!regex_file) {
        cerr << "Cannot open regex file: " << argv[1] << "\n";
        return 1;
    }

    vector<regex> regexes;
    vector<bool> valid;

    string line;
    while (getline(regex_file, line)) {
        string pattern = space_del(line);
        if (pattern.empty()) {
            continue;
        }

        try {
            regexes.push_back(regex(pattern));
            valid.push_back(true);
        } catch (const regex_error&) {
            regexes.push_back(regex("a^"));
            valid.push_back(false);
        }
    }

    ifstream text_file(argv[2]);
    if (!text_file) {
        cerr << "Cannot open text file: " << argv[2] << "\n";
        return 1;
    }

    ofstream output_file(argv[3]);
    if (!output_file) {
        cerr << "Cannot open output file: " << argv[3] << "\n";
        return 1;
    }

    while (getline(text_file, line)) {
        string text = space_del(line);
        if (text.empty()) {
            continue;
        }

        for (size_t i = 0; i < regexes.size(); ++i) {
            if (i != 0) {
                output_file << ' ';
            }

            if (!valid[i]) {
                output_file << -1;
            } else {
                output_file << findall(regexes[i], text);
            }
        }
        output_file << '\n';
    }

    return 0;
}
