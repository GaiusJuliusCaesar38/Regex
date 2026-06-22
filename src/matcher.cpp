#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace std;

using unicode = uint32_t;
using unicodes = vector<unicode>;

unicodes utf8_to_uint32(const string& s) {
    unicodes out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);

        if (c < 128) {
            out.push_back(c);
            ++i;
        } else if ((c >> 5) == 6 && i + 1 < s.size()) {
            unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
            out.push_back(((c & 31) << 6) | (b1 & 63));
            i += 2;
        } else if ((c >> 4) == 14 && i + 2 < s.size()) {
            unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
            unsigned char b2 = static_cast<unsigned char>(s[i + 2]);
            out.push_back(((c & 15) << 12) | ((b1 & 63) << 6) | (b2 & 63));
            i += 3;
        } else if ((c >> 3) == 30 && i + 3 < s.size()) {
            unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
            unsigned char b2 = static_cast<unsigned char>(s[i + 2]);
            unsigned char b3 = static_cast<unsigned char>(s[i + 3]);
            out.push_back(((c & 7) << 18) | ((b1 & 63) << 12) |
                          ((b2 & 63) << 6) | (b3 & 63));
            i += 4;
        } else {
            out.push_back(c);
            ++i;
        }
    }
    return out;
}

bool is_space(unicode c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

unicodes strip_text(const unicodes& s) {
    size_t l = 0;
    size_t r = s.size();
    while (l < r && is_space(s[l])) ++l;
    while (r > l && is_space(s[r - 1])) --r;
    return unicodes(s.begin() + static_cast<long long>(l),
                    s.begin() + static_cast<long long>(r));
}

enum Type {
    EMPTY,
    SYMBOL,
    ANY,
    WORD,
    DIGIT,
    SPACE,
    CON,
    OR,
    STAR
};

struct Node {
    Type type;
    unicode ch;
    vector<int> child;

    Node(Type t = EMPTY, unicode c = 0) : type(t), ch(c) {}
};

struct Regex {
    vector<Node> nodes;
    int root;
    bool ok;
};

class Parser {
public:
    Parser(const unicodes& p) : p(p), pos(0), bad(false) {}

    Regex parse() {
        Regex r;
        r.root = parse_or();
        r.nodes = nodes;
        r.ok = !bad && pos == p.size();
        return r;
    }

private:
    unicodes p;
    size_t pos;
    bool bad;
    vector<Node> nodes;

    int add(Node n) {
        nodes.push_back(n);
        return static_cast<int>(nodes.size()) - 1;
    }

    unicode peek() const {
        return pos < p.size() ? p[pos] : 0;
    }

    unicode get() {
        return pos < p.size() ? p[pos++] : 0;
    }

    int join(Type t, const vector<int>& v) {
        if (v.empty()) return add(Node(EMPTY));
        if (v.size() == 1) return v[0];
        Node n(t);
        n.child = v;
        return add(n);
    }

    int parse_or() {
        vector<int> parts;
        parts.push_back(parse_cat());

        while (!bad && peek() == '|') {
            get();
            parts.push_back(parse_cat());
        }
        return join(OR, parts);
    }

    int parse_cat() {
        vector<int> parts;
        while (!bad && pos < p.size() && peek() != ')' && peek() != '|') {
            parts.push_back(parse_star());
        }
        return join(CON, parts);
    }

    int parse_star() {
        int v = parse_atom();
        bool already = false;

        while (!bad && peek() == '*') {
            get();
            if (already) {
                bad = true;
                break;
            }
            already = true;
            Node n(STAR);
            n.child.push_back(v);
            v = add(n);
        }
        return v;
    }

    int parse_atom() {
        if (pos >= p.size()) {
            bad = true;
            return add(Node(EMPTY));
        }

        unicode c = get();

        if (c == '(') {
            int inside = parse_or();
            if (peek() != ')') {
                bad = true;
                return inside;
            }
            get();
            return inside;
        }

        if (c == ')' || c == '*') {
            bad = true;
            return add(Node(EMPTY));
        }

        if (c == '.') {
            return add(Node(ANY));
        }

        if (c == '\\') {
            if (pos >= p.size()) {
                bad = true;
                return add(Node(EMPTY));
            }
            unicode e = get();
            if (e == 'w') return add(Node(WORD));
            if (e == 'd') return add(Node(DIGIT));
            if (e == 's') return add(Node(SPACE));
            if ((e >= 'a' && e <= 'z') || (e >= 'A' && e <= 'Z')) {
                bad = true;
                return add(Node(EMPTY));
            }
            return add(Node(SYMBOL, e));
        }

        return add(Node(SYMBOL, c));
    }
};

class Matcher {
public:
    Matcher(const Regex& r, const unicodes& s)
        : r(r),
          s(s),
          min_len(r.nodes.size(), -1),
          memo(r.nodes.size(), vector<vector<int> >(s.size() + 1)),
          used(r.nodes.size(), vector<char>(s.size() + 1, 0)),
          literal_ok(false),
          one_star_ok(false) {
        calc_min_len(r.root);

        unicodes tmp;
        literal_ok = make_literal(r.root, tmp) && !tmp.empty();
        if (literal_ok) literal = tmp;

        const Node& root = r.nodes[r.root];
        if (root.type == STAR && is_one_char_node(root.child[0])) {
            one_star_ok = true;
            one_star_type = r.nodes[root.child[0]].type;
            one_star_ch = r.nodes[root.child[0]].ch;
        }
    }

    long long findall() {
        if (literal_ok) return count_literal();
        if (one_star_ok) return count_one_star();

        long long ans = 0;
        size_t pos = 0;
        bool need_non_empty_here = false;

        while (pos <= s.size()) {
            if (need_non_empty_here) {
                int e = can_start_here(pos) ? first_match(pos, false) : -1;
                if (e >= 0) {
                    ++ans;
                    pos = static_cast<size_t>(e);
                } else {
                    ++pos;
                }
                need_non_empty_here = false;
                continue;
            }

            bool found = false;
            for (size_t start = pos; start <= s.size(); ++start) {
                if (!can_start_here(start)) continue;

                int e = first_match(start, true);
                if (e >= 0) {
                    ++ans;
                    need_non_empty_here = static_cast<size_t>(e) == start;
                    pos = static_cast<size_t>(e);
                    found = true;
                    break;
                }
            }
            if (!found) break;
        }

        return ans;
    }

private:
    const Regex& r;
    const unicodes& s;
    vector<int> min_len;
    vector<vector<vector<int> > > memo;
    vector<vector<char> > used;
    bool literal_ok;
    unicodes literal;
    bool one_star_ok;
    Type one_star_type;
    unicode one_star_ch;

    bool good_char(Type t, unicode c, unicode need) {
        if (t == SYMBOL) return c == need;
        if (t == ANY) return c != '\n';
        if (t == DIGIT) return c >= '0' && c <= '9';
        if (t == SPACE) return is_space(c);
        if (t == WORD) return c == '_' || (c >= '0' && c <= '9') ||
                                (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                c >= 128;
        return false;
    }

    bool can_start_here(size_t pos) {
        if (min_len[r.root] == 0) return true;
        if (pos >= s.size()) return false;
        return can_start_with(r.root, s[pos]);
    }

    bool can_start_with(int id, unicode c) {
        const Node& n = r.nodes[id];

        if (n.type == SYMBOL || n.type == ANY || n.type == WORD ||
            n.type == DIGIT || n.type == SPACE) {
            return good_char(n.type, c, n.ch);
        }

        if (n.type == EMPTY) {
            return false;
        }

        if (n.type == STAR) {
            return can_start_with(n.child[0], c);
        }

        if (n.type == OR) {
            for (size_t i = 0; i < n.child.size(); ++i) {
                if (can_start_with(n.child[i], c)) return true;
            }
            return false;
        }

        if (n.type == CON) {
            for (size_t i = 0; i < n.child.size(); ++i) {
                if (can_start_with(n.child[i], c)) return true;
                if (min_len[n.child[i]] > 0) return false;
            }
        }

        return false;
    }

    int calc_min_len(int id) {
        if (min_len[id] != -1) return min_len[id];

        const Node& n = r.nodes[id];
        int ans = 0;

        if (n.type == EMPTY || n.type == STAR) {
            ans = 0;
        } else if (is_one_char_node(id)) {
            ans = 1;
        } else if (n.type == CON) {
            for (size_t i = 0; i < n.child.size(); ++i) {
                ans += calc_min_len(n.child[i]);
            }
        } else if (n.type == OR) {
            ans = calc_min_len(n.child[0]);
            for (size_t i = 1; i < n.child.size(); ++i) {
                ans = min(ans, calc_min_len(n.child[i]));
            }
        }

        min_len[id] = ans;
        return ans;
    }

    bool is_one_char_node(int id) const {
        Type t = r.nodes[id].type;
        return t == SYMBOL || t == ANY || t == WORD || t == DIGIT || t == SPACE;
    }

    bool make_literal(int id, unicodes& out) const {
        const Node& n = r.nodes[id];
        if (n.type == SYMBOL) {
            out.push_back(n.ch);
            return true;
        }
        if (n.type == CON) {
            size_t old_size = out.size();
            for (size_t i = 0; i < n.child.size(); ++i) {
                if (!make_literal(n.child[i], out)) {
                    out.resize(old_size);
                    return false;
                }
            }
            return true;
        }
        return false;
    }

    bool literal_at(size_t pos) const {
        if (pos + literal.size() > s.size()) return false;
        for (size_t i = 0; i < literal.size(); ++i) {
            if (s[pos + i] != literal[i]) return false;
        }
        return true;
    }

    long long count_literal() const {
        long long ans = 0;
        size_t pos = 0;

        while (pos + literal.size() <= s.size()) {
            if (literal_at(pos)) {
                ++ans;
                pos += literal.size();
            } else {
                ++pos;
            }
        }

        return ans;
    }

    long long count_one_star() {
        long long ans = 0;
        size_t pos = 0;

        while (pos < s.size()) {
            if (good_char(one_star_type, s[pos], one_star_ch)) {
                ++ans;
                while (pos < s.size() && good_char(one_star_type, s[pos], one_star_ch)) {
                    ++pos;
                }
            } else {
                ++ans;
                ++pos;
            }
        }

        return ans + 1;
    }

    void add_unique(vector<int>& v, int x) {
        if (find(v.begin(), v.end(), x) == v.end()) v.push_back(x);
    }

    int first_match(size_t pos, bool allow_empty) {
        if (r.nodes[r.root].type == OR) {
            const Node& root = r.nodes[r.root];
            for (size_t i = 0; i < root.child.size(); ++i) {
                const vector<int>& ends = match(root.child[i], pos);
                for (size_t j = 0; j < ends.size(); ++j) {
                    if (allow_empty || static_cast<size_t>(ends[j]) != pos) return ends[j];
                }
            }
            return -1;
        }

        const vector<int>& ends = match(r.root, pos);
        for (size_t i = 0; i < ends.size(); ++i) {
            if (allow_empty || static_cast<size_t>(ends[i]) != pos) return ends[i];
        }
        return -1;
    }

    const vector<int>& match(int id, size_t pos) {
        if (used[id][pos]) return memo[id][pos];

        vector<int> res;
        const Node& n = r.nodes[id];

        if (pos + static_cast<size_t>(min_len[id]) > s.size()) {
            used[id][pos] = 1;
            return memo[id][pos];
        }

        if (n.type == EMPTY) {
            res.push_back(static_cast<int>(pos));
        } else if (n.type == SYMBOL || n.type == ANY || n.type == WORD ||
                   n.type == DIGIT || n.type == SPACE) {
            if (pos < s.size() && good_char(n.type, s[pos], n.ch)) {
                res.push_back(static_cast<int>(pos + 1));
            }
        } else if (n.type == OR) {
            for (size_t i = 0; i < n.child.size(); ++i) {
                const vector<int>& tmp = match(n.child[i], pos);
                for (size_t j = 0; j < tmp.size(); ++j) add_unique(res, tmp[j]);
            }
        } else if (n.type == CON) {
            vector<int> cur(1, static_cast<int>(pos));
            for (size_t i = 0; i < n.child.size(); ++i) {
                vector<int> next;
                for (size_t j = 0; j < cur.size(); ++j) {
                    const vector<int>& tmp = match(n.child[i], cur[j]);
                    for (size_t k = 0; k < tmp.size(); ++k) add_unique(next, tmp[k]);
                }
                cur = next;
                if (cur.empty()) break;
            }
            res = cur;
        } else if (n.type == STAR) {
            if (is_one_char_node(n.child[0])) {
                const Node& repeated = r.nodes[n.child[0]];
                size_t end = pos;

                while (end < s.size() && good_char(repeated.type, s[end], repeated.ch)) {
                    ++end;
                }

                while (true) {
                    add_unique(res, static_cast<int>(end));
                    if (end == pos) break;
                    --end;
                }
            } else {
                const vector<int>& first = match(n.child[0], pos);
                for (size_t i = 0; i < first.size(); ++i) {
                    if (static_cast<size_t>(first[i]) == pos) {
                        add_unique(res, static_cast<int>(pos));
                    } else if (static_cast<size_t>(first[i]) > pos) {
                        const vector<int>& tail = match(id, first[i]);
                        for (size_t j = 0; j < tail.size(); ++j) add_unique(res, tail[j]);
                    }
                }
                add_unique(res, static_cast<int>(pos));
            }
        }

        memo[id][pos].swap(res);
        used[id][pos] = 1;
        return memo[id][pos];
    }
};

int main(int argc, char** argv) {
    ifstream re(argv[1]);
    ifstream text_file(argv[2]);
    ofstream out(argv[3]);

    if (!re || !text_file || !out) {
        cerr << "Cannot open one of files\n";
        return 1;
    }

    vector<Regex> regexes;
    string line;

    while (getline(re, line)) {
        unicodes p = strip_text(utf8_to_uint32(line));
        if (p.empty()) continue;
        Parser parser(p);
        regexes.push_back(parser.parse());
    }

    while (getline(text_file, line)) {
        unicodes text = strip_text(utf8_to_uint32(line));
        if (text.empty()) continue;

        for (size_t i = 0; i < regexes.size(); ++i) {
            if (i) out << ' ';

            if (!regexes[i].ok) {
                out << -1;
            } else {
                Matcher m(regexes[i], text);
                out << m.findall();
            }
        }
        out << '\n';
    }

    return 0;
}
