#include <chrono>
#include <clocale>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

using namespace std;
using namespace std::chrono;

#ifdef _WIN32
// Перевод UTF-8 строки в UTF-16: нужен, чтобы открывать файлы
// с кириллицей в пути без <filesystem> (работает и в старых MSVC).
wstring utf8ToWide(const string& s) {
    if (s.empty()) return wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, NULL, 0);
    if (n <= 0) return wstring();
    wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    w.resize((size_t)n - 1); // убираем завершающий ноль
    return w;
}
#endif

// Чтение текстового файла целиком (UTF-8). Открываем через WinAPI,
// чтобы не зависеть от поддержки wchar_t в ifstream разными компиляторами.
bool readTextFile(const string& filename, string& content) {
    content.clear();
#ifdef _WIN32
    HANDLE h = CreateFileW(utf8ToWide(filename).c_str(), GENERIC_READ,
                           FILE_SHARE_READ, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(h, buf, sizeof(buf), &got, NULL) && got > 0) {
        content.append(buf, (size_t)got);
    }
    CloseHandle(h);
#else
    ifstream fin(filename.c_str(), ios::binary);
    if (!fin.is_open()) return false;
    char buf[4096];
    while (fin.read(buf, sizeof(buf)) || fin.gcount() > 0) {
        content.append(buf, (size_t)fin.gcount());
    }
    fin.close();
#endif

    // Пропускаем BOM, если файл сохранён в UTF-8 с BOM.
    if (content.size() >= 3 &&
        (unsigned char)content[0] == 0xEF &&
        (unsigned char)content[1] == 0xBB &&
        (unsigned char)content[2] == 0xBF) {
        content.erase(0, 3);
    }

    // Переводы строк заменяем на пробелы: строки склеиваются в одну последовательность.
    string text;
    text.reserve(content.size());
    for (size_t i = 0; i < content.size(); i++) {
        char c = content[i];
        if (c == '\r') continue;
        if (c == '\n') c = ' ';
        text += c;
    }
    content.swap(text);
    return true;
}

// ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ 

bool isDigit(char c) { return c >= '0' && c <= '9'; }

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool isPunct(char c) {
    return c == '.' || c == ',' || c == '!' || c == '?' || c == ';' ||
           c == ':' || c == '-' || c == '(' || c == ')' || c == '"' ||
           c == '\'';
}

// Длина UTF-8 символа в байтах по первому байту.
int utf8Len(unsigned char c) {
    if ((c & 0x80) == 0) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

// Проверка, является ли символ (UTF-8) латинской или русской буквой.
bool isLetterSym(const string& sym) {
    if (sym.size() == 1) {
        char c = sym[0];
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    }
    if (sym.size() == 2) {
        unsigned char c1 = (unsigned char)sym[0];
        unsigned char c2 = (unsigned char)sym[1];
        if (c1 == 0xD0) {
            if (c2 == 0x81 || (c2 >= 0x90 && c2 <= 0xAF)) return true; // Ё, А-Я
            if (c2 >= 0xB0 && c2 <= 0xBF) return true;                 // а-п
        }
        if (c1 == 0xD1) {
            if (c2 == 0x91 || (c2 >= 0x80 && c2 <= 0x8F)) return true; // ё, р-я
        }
    }
    return false;
}

// Проверка символа «…» (U+2026) в UTF-8.
bool isEllipsisAt(const string& s, size_t pos) {
    if (pos + 2 < s.size() &&
        (unsigned char)s[pos] == 0xE2 &&
        (unsigned char)s[pos + 1] == 0x80 &&
        (unsigned char)s[pos + 2] == 0xA6) {
        return true;
    }
    return false;
}

string makeSym(unsigned char b1, unsigned char b2) {
    string r;
    r += (char)b1;
    r += (char)b2;
    return r;
}

// Сменить регистр одного символа (латиница и кириллица).
string convertSymCase(const string& sym, bool upper) {
    if (sym.size() == 1) {
        char c = sym[0];
        if (c >= 'a' && c <= 'z')
            return string(1, upper ? (char)(c - 'a' + 'A') : c);
        if (c >= 'A' && c <= 'Z')
            return string(1, upper ? c : (char)(c - 'A' + 'a'));
        return sym;
    }
    if (sym.size() == 2) {
        unsigned char c1 = (unsigned char)sym[0];
        unsigned char c2 = (unsigned char)sym[1];
        bool isUpper = false, isLower = false;
        if (c1 == 0xD0) {
            if (c2 == 0x81) isUpper = true;
            else if (c2 >= 0x90 && c2 <= 0xAF) isUpper = true;
            else if (c2 >= 0xB0 && c2 <= 0xBF) isLower = true;
        } else if (c1 == 0xD1) {
            if (c2 == 0x91) isLower = true;
            else if (c2 >= 0x80 && c2 <= 0x8F) isLower = true;
        }
        if (isUpper) {
            if (upper) return sym;
            if (c1 == 0xD0 && c2 == 0x81) return makeSym(0xD1, 0x91);                        // Ё -> ё
            if (c1 == 0xD0 && c2 >= 0x90 && c2 <= 0x9F) return makeSym(0xD0, c2 + 0x20);    // А-П -> а-п
            if (c1 == 0xD0 && c2 >= 0xA0 && c2 <= 0xAF) return makeSym(0xD1, c2 - 0x20);    // Р-Я -> р-я
            return sym;
        }
        if (isLower) {
            if (!upper) return sym;
            if (c1 == 0xD1 && c2 == 0x91) return makeSym(0xD0, 0x81);                        // ё -> Ё
            if (c1 == 0xD0 && c2 >= 0xB0 && c2 <= 0xBF) return makeSym(0xD0, c2 - 0x20);    // а-п -> А-П
            if (c1 == 0xD1 && c2 >= 0x80 && c2 <= 0x8F) return makeSym(0xD0, c2 + 0x20);    // р-я -> Р-Я
            return sym;
        }
        return sym;
    }
    return sym;
}

string toLowerSym(const string& sym) {
    return convertSymCase(sym, false);
}

// Разбиение строки на UTF-8 символы.
vector<string> toSymbols(const string& s) {
    vector<string> syms;
    size_t pos = 0;
    while (pos < s.size()) {
        unsigned char c = (unsigned char)s[pos];
        int l = utf8Len(c);
        if (pos + (size_t)l > s.size()) l = 1;
        syms.push_back(s.substr(pos, l));
        pos += l;
    }
    return syms;
}

// Первая буква прописная, остальные строчные (для каждого слова).
string fixCase(const string& word) {
    vector<string> syms = toSymbols(word);
    string result;
    bool firstLetterDone = false;
    for (size_t i = 0; i < syms.size(); i++) {
        if (!firstLetterDone && isLetterSym(syms[i])) {
            result += convertSymCase(syms[i], true);
            firstLetterDone = true;
        } else {
            result += convertSymCase(syms[i], false);
        }
    }
    return result;
}

//  РАЗБИЕНИЕ НА СЛОВА 

vector<string> splitWords(const string& s) {
    vector<string> words;
    string cur;
    for (size_t i = 0; i < s.size(); i++) {
        if (isSpace(s[i])) {
            if (!cur.empty()) {
                words.push_back(cur);
                cur.clear();
            }
        } else {
            cur += s[i];
        }
    }
    if (!cur.empty()) words.push_back(cur);
    return words;
}

void printWordsLine(const vector<string>& words) {
    for (size_t i = 0; i < words.size(); i++) {
        if (i) cout << ' ';
        cout << words[i];
    }
    cout << endl;
}

// НОРМАЛИЗАЦИЯ (ПУНКТ 2) 

string normalize(const string& input) {
    // 1. Лишние пробелы: соседние схлопываем в один, пробел перед точкой убираем.
    string s;
    bool prevSpace = false;
    for (size_t i = 0; i < input.size(); i++) {
        char c = input[i];
        if (isSpace(c)) {
            if (!prevSpace && !s.empty()) {
                s += ' ';
                prevSpace = true;
            }
        } else {
            if (c == '.' && !s.empty() && s[s.size() - 1] == ' ') {
                s.erase(s.size() - 1);
            }
            s += c;
            prevSpace = false;
        }
    }
    while (!s.empty() && s[s.size() - 1] == ' ') s.erase(s.size() - 1);

    // 2. Из подряд идущих знаков препинания оставляем один (кроме «…»).
    string s2;
    for (size_t i = 0; i < s.size(); i++) {
        if (isEllipsisAt(s, i)) {
            s2 += s.substr(i, 3);
            i += 2;
            continue;
        }
        char c = s[i];
        if (isPunct(c) && !s2.empty() && isPunct(s2[s2.size() - 1])) continue;
        s2 += c;
    }

    // 3. Делим на слова и исправляем регистр каждого слова:
    //    первая буква прописная, остальные строчные.
    vector<string> words = splitWords(s2);
    string result;
    for (size_t i = 0; i < words.size(); i++) {
        if (i > 0) result += ' ';
        result += fixCase(words[i]);
    }
    return result;
}

//  ПУНКТ 3: ВЫБОРКА СЛОВ 

void printReverse(const vector<string>& words) {
    cout << "Слова в обратном порядке:" << endl;
    for (size_t i = 0; i < words.size(); i++) {
        if (i) cout << ' ';
        cout << words[words.size() - 1 - i];
    }
    cout << endl << endl;
}

// Лексикографическое сравнение без учёта регистра (посимвольно, вручную).
bool lessAlphabet(const string& a, const string& b) {
    vector<string> sa = toSymbols(a);
    vector<string> sb = toSymbols(b);
    size_t n = sa.size() < sb.size() ? sa.size() : sb.size();
    for (size_t i = 0; i < n; i++) {
        string x = toLowerSym(sa[i]);
        string y = toLowerSym(sb[i]);
        if (x != y) return x < y;
    }
    return sa.size() < sb.size();
}

void printAlphabetical(vector<string> words) {
    // Пузырьковая сортировка (без std::sort).
    for (size_t i = 0; i + 1 < words.size(); i++) {
        for (size_t j = 0; j + 1 < words.size() - i; j++) {
            if (lessAlphabet(words[j + 1], words[j])) {
                string tmp = words[j];
                words[j] = words[j + 1];
                words[j + 1] = tmp;
            }
        }
    }
    cout << "Слова в алфавитном порядке:" << endl;
    printWordsLine(words);
    cout << endl;
}

void printNoDigits(const vector<string>& words) {
    vector<string> result;
    for (size_t i = 0; i < words.size(); i++) {
        vector<string> syms = toSymbols(words[i]);
        bool hasDigit = false;
        for (size_t j = 0; j < syms.size(); j++) {
            if (syms[j].size() == 1 && isDigit(syms[j][0])) {
                hasDigit = true;
                break;
            }
        }
        if (!hasDigit) result.push_back(words[i]);
    }
    cout << "Слова без цифр:" << endl;
    printWordsLine(result);
    cout << endl;
}

void printRepeatedLetters(const vector<string>& words) {
    vector<string> result;
    for (size_t i = 0; i < words.size(); i++) {
        vector<string> syms = toSymbols(words[i]);
        bool found = false;
        for (size_t a = 0; a < syms.size() && !found; a++) {
            if (!isLetterSym(syms[a])) continue;
            string la = toLowerSym(syms[a]);
            for (size_t b = a + 1; b < syms.size(); b++) {
                if (isLetterSym(syms[b]) && la == toLowerSym(syms[b])) {
                    found = true;
                    break;
                }
            }
        }
        if (found) result.push_back(words[i]);
    }
    cout << "Слова с повторяющимися буквами:" << endl;
    printWordsLine(result);
    cout << endl;
}

void printFirstLetterRepeated(const vector<string>& words) {
    vector<string> result;
    for (size_t i = 0; i < words.size(); i++) {
        vector<string> syms = toSymbols(words[i]);
        // Ищем первую букву слова (пропуская знаки препинания и цифры).
        size_t firstIdx = syms.size();
        for (size_t j = 0; j < syms.size(); j++) {
            if (isLetterSym(syms[j])) {
                firstIdx = j;
                break;
            }
        }
        if (firstIdx == syms.size()) continue;

        string first = toLowerSym(syms[firstIdx]);
        bool found = false;
        for (size_t j = firstIdx + 1; j < syms.size(); j++) {
            if (isLetterSym(syms[j]) && toLowerSym(syms[j]) == first) {
                found = true;
                break;
            }
        }
        if (found) result.push_back(words[i]);
    }
    cout << "Слова, где первая буква встречается ещё раз:" << endl;
    printWordsLine(result);
    cout << endl;
}

void analyzeWord(const string& word, bool& hasLetter, bool& hasDigit) {
    hasLetter = false;
    hasDigit = false;
    vector<string> syms = toSymbols(word);
    for (size_t i = 0; i < syms.size(); i++) {
        if (isLetterSym(syms[i])) hasLetter = true;
        else if (syms[i].size() == 1 && isDigit(syms[i][0])) hasDigit = true;
    }
}

void printGrouped(const vector<string>& words) {
    vector<string> onlyLetters, onlyDigits, mixed, other;
    for (size_t i = 0; i < words.size(); i++) {
        bool hasLetter = false, hasDigit = false;
        analyzeWord(words[i], hasLetter, hasDigit);
        if (hasLetter && !hasDigit) onlyLetters.push_back(words[i]);
        else if (!hasLetter && hasDigit) onlyDigits.push_back(words[i]);
        else if (hasLetter && hasDigit) mixed.push_back(words[i]);
        else other.push_back(words[i]);
    }
    cout << "Только буквы:" << endl;
    printWordsLine(onlyLetters);
    cout << endl;
    cout << "Только цифры:" << endl;
    printWordsLine(onlyDigits);
    cout << endl;
    cout << "Буквы и цифры:" << endl;
    printWordsLine(mixed);
    cout << endl;
    if (!other.empty()) {
        cout << "Только знаки препинания:" << endl;
        printWordsLine(other);
        cout << endl;
    }
}

//  ПУНКТ 4: ПРЕОБРАЗОВАНИЕ СЛОВ 

string upperFirstLetter(const string& word) {
    vector<string> syms = toSymbols(word);
    string res;
    bool done = false;
    for (size_t j = 0; j < syms.size(); j++) {
        if (!done && isLetterSym(syms[j])) {
            res += convertSymCase(syms[j], true);
            done = true;
        } else {
            res += syms[j];
        }
    }
    return res;
}

void taskFirstUpper(const vector<string>& words) {
    cout << "4.1 Первая буква прописная во всех словах:" << endl;
    for (size_t i = 0; i < words.size(); i++) {
        if (i) cout << ' ';
        cout << upperFirstLetter(words[i]);
    }
    cout << endl << endl;
}

void taskCountSymbols(const vector<string>& words) {
    cout << "4.2 Количество символов в каждом слове:" << endl;
    for (size_t i = 0; i < words.size(); i++) {
        cout << words[i] << " - " << toSymbols(words[i]).size() << endl;
    }
    cout << endl;
}

void taskRemoveChars(const vector<string>& words) {
    cout << "4.3 Удалить заданный набор символов." << endl;
    cout << "Введите набор букв и/или цифр для удаления: ";
    string toRemove;
    getline(cin, toRemove);
    vector<string> removeSyms = toSymbols(toRemove);

    cout << "Результат:" << endl;
    for (size_t i = 0; i < words.size(); i++) {
        vector<string> syms = toSymbols(words[i]);
        string res;
        for (size_t j = 0; j < syms.size(); j++) {
            bool skip = false;
            for (size_t k = 0; k < removeSyms.size(); k++) {
                if (syms[j] == removeSyms[k]) {
                    skip = true;
                    break;
                }
            }
            if (!skip) res += syms[j];
        }
        if (i) cout << ' ';
        cout << res;
    }
    cout << endl << endl;
}

void taskDigitsToLetters(const vector<string>& words) {
    cout << "4.4 Замена цифр на латинские буквы (1->a, ..., 9->i):" << endl;
    for (size_t i = 0; i < words.size(); i++) {
        string res;
        for (size_t j = 0; j < words[i].size(); j++) {
            char c = words[i][j];
            if (isDigit(c)) {
                int d = c - '0';
                if (d >= 1 && d <= 9) res += (char)('a' + d - 1);
                else res += c; // 0 не заменяется
            } else {
                res += c;
            }
        }
        if (i) cout << ' ';
        cout << res;
    }
    cout << endl << endl;
}

void taskMoveDigitsToEnd(const vector<string>& words) {
    cout << "4.5 Цифры перемещены в конец слова:" << endl;
    for (size_t i = 0; i < words.size(); i++) {
        vector<string> syms = toSymbols(words[i]);
        string letters, digits;
        for (size_t j = 0; j < syms.size(); j++) {
            if (syms[j].size() == 1 && isDigit(syms[j][0])) digits += syms[j];
            else letters += syms[j];
        }
        if (i) cout << ' ';
        cout << letters + digits;
    }
    cout << endl << endl;
}

void taskVerticalChars(const vector<string>& words) {
    cout << "4.6 Каждый символ с новой строки:" << endl;
    for (size_t i = 0; i < words.size(); i++) {
        vector<string> syms = toSymbols(words[i]);
        for (size_t j = 0; j < syms.size(); j++) cout << syms[j] << endl;
    }
    cout << endl;
}

void taskColumns(const vector<string>& words) {
    cout << "4.7 Слова в колонках (выравнивание по правой границе):" << endl;
    int n = (int)words.size();
    if (n == 0) {
        cout << "(нет слов)" << endl << endl;
        return;
    }
    int cols = (n <= 4) ? 2 : 3;
    if (cols > n) cols = n;
    int rows = (n + cols - 1) / cols;

    vector<int> lens(n);
    for (int i = 0; i < n; i++) lens[i] = (int)toSymbols(words[i]).size();

    vector<int> colWidth(cols, 0);
    for (int i = 0; i < n; i++) {
        int col = i / rows;
        if (col >= cols) col = cols - 1;
        if (lens[i] > colWidth[col]) colWidth[col] = lens[i];
    }

    // Заполнение по столбцам, выравнивание по правому краю колонки.
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            int idx = c * rows + r;
            if (idx >= n) continue;
            const string& w = words[idx];
            for (int p = 0; p < colWidth[c] - lens[idx]; p++) cout << ' ';
            cout << w;
            if (c < cols - 1) cout << "  ";
        }
        cout << endl;
    }
    cout << endl;
}

// ПУНКТ 5: ПОИСК ПОДСТРОКИ 

// Наивный (линейный) поиск всех вхождений: O(n * m).
vector<int> naiveSearch(const string& text, const string& pat) {
    vector<int> res;
    int n = (int)text.size();
    int m = (int)pat.size();
    if (m == 0 || m > n) return res;
    for (int i = 0; i + m <= n; i++) {
        int j = 0;
        while (j < m && text[i + j] == pat[j]) j++;
        if (j == m) res.push_back(i);
    }
    return res;
}

// Кнут-Моррис-Пратт: O(n + m) с префикс-функцией.
vector<int> kmpSearch(const string& text, const string& pat) {
    vector<int> res;
    int n = (int)text.size();
    int m = (int)pat.size();
    if (m == 0 || m > n) return res;

    vector<int> pi(m, 0);
    for (int i = 1; i < m; i++) {
        int j = pi[i - 1];
        while (j > 0 && pat[i] != pat[j]) j = pi[j - 1];
        if (pat[i] == pat[j]) j++;
        pi[i] = j;
    }

    int j = 0;
    for (int i = 0; i < n; i++) {
        while (j > 0 && text[i] != pat[j]) j = pi[j - 1];
        if (text[i] == pat[j]) j++;
        if (j == m) {
            res.push_back(i - m + 1);
            j = pi[j - 1];
        }
    }
    return res;
}

// Бойер-Мур: эвристики «плохого символа» и «хорошего суффикса».
vector<int> bmSearch(const string& text, const string& pat) {
    vector<int> res;
    int n = (int)text.size();
    int m = (int)pat.size();
    if (m == 0 || m > n) return res;

    // Таблица «плохого символа»: последняя позиция символа в образце.
    int bad[256];
    for (int i = 0; i < 256; i++) bad[i] = -1;
    for (int i = 0; i < m; i++) bad[(unsigned char)pat[i]] = i;

    // Таблица «хорошего суффикса» (1-based индексы, как в классическом описании).
    vector<int> bpos(m + 1, 0);
    vector<int> shift(m + 1, 0);
    int i = m, j = m + 1;
    bpos[i] = j;
    while (i > 0) {
        while (j <= m && pat[i - 1] != pat[j - 1]) {
            if (shift[j] == 0) shift[j] = j - i;
            j = bpos[j];
        }
        i--;
        j--;
        bpos[i] = j;
    }
    j = bpos[0];
    for (i = 0; i <= m; i++) {
        if (shift[i] == 0) shift[i] = j;
        if (i == j) j = bpos[j];
    }

    int s = 0;
    while (s <= n - m) {
        j = m - 1;
        while (j >= 0 && pat[j] == text[s + j]) j--;
        if (j < 0) {
            res.push_back(s);
            s += shift[0];
        } else {
            int badShift = j - bad[(unsigned char)text[s + j]];
            int goodShift = shift[j + 1];
            int step = badShift > goodShift ? badShift : goodShift;
            if (step < 1) step = 1;
            s += step;
        }
    }
    return res;
}

int bytePosToCharPos(const string& text, int bytePos) {
    int charPos = 0;
    int i = 0;
    while (i < bytePos && i < (int)text.size()) {
        unsigned char c = (unsigned char)text[i];
        i += utf8Len(c);
        charPos++;
    }
    return charPos;
}

void printPositions(const vector<int>& pos, const string& text) {
    if (pos.empty()) {
        cout << "(нет вхождений)";
        return;
    }
    cout << "байты: ";
    for (size_t i = 0; i < pos.size(); i++) {
        if (i) cout << ", ";
        cout << pos[i];
    }
    cout << " | символы: ";
    for (size_t i = 0; i < pos.size(); i++) {
        if (i) cout << ", ";
        cout << bytePosToCharPos(text, pos[i]);
    }
}

// Среднее время одного вызова в микросекундах (steady_clock).
template <typename Func>
double measureAverageMicros(Func func, int iterations) {
    volatile size_t sink = 0;
    auto t1 = steady_clock::now();
    for (int i = 0; i < iterations; i++) sink = sink + func().size();
    auto t2 = steady_clock::now();
    (void)sink;
    return duration<double, micro>(t2 - t1).count() / iterations;
}

void taskSubstringSearch(const string& text) {
    cout << "5. Поиск подстроки тремя алгоритмами:" << endl;
    cout << "Введите подстроку для поиска: ";
    string pat;
    getline(cin, pat);

    if (pat.empty()) {
        cout << "Пустая подстрока — поиск невозможен." << endl << endl;
        return;
    }

    cout << "Текст: " << text << endl;
    cout << "Образец: " << pat << endl << endl;

    vector<int> r1 = naiveSearch(text, pat);
    vector<int> r2 = kmpSearch(text, pat);
    vector<int> r3 = bmSearch(text, pat);

    const int ITER = 1000;
    double d1 = measureAverageMicros([&]() { return naiveSearch(text, pat); }, ITER);
    double d2 = measureAverageMicros([&]() { return kmpSearch(text, pat); }, ITER);
    double d3 = measureAverageMicros([&]() { return bmSearch(text, pat); }, ITER);

    cout << "Линейный поиск:" << endl;
    printPositions(r1, text);
    cout << "  время: " << d1 << " мкс" << endl << endl;

    cout << "КМП:" << endl;
    printPositions(r2, text);
    cout << "  время: " << d2 << " мкс" << endl << endl;

    cout << "Бойер-Мур:" << endl;
    printPositions(r3, text);
    cout << "  время: " << d3 << " мкс" << endl << endl;

    bool same = (r1 == r2 && r2 == r3);
    cout << "Результаты совпадают: " << (same ? "ДА" : "НЕТ") << endl << endl;
}

void benchmarkSearch(const string& baseText, const vector<string>& patterns) {
    cout << "5. Сравнение скорости алгоритмов на разной длине текста и образца:" << endl << endl;
    const int mults[] = {1, 10, 100};
    const int ITER = 200;

    for (size_t pi = 0; pi < patterns.size(); pi++) {
        const string& pat = patterns[pi];
        cout << "Образец: \"" << pat << "\" (" << toSymbols(pat).size()
             << " символов, " << pat.size() << " байт)" << endl;
        cout << "Текст (повторов) | Наивный (мкс) | КМП (мкс) | Бойер-Мур (мкс)" << endl;
        cout << "----------------------------------------------------------------" << endl;

        for (int mi = 0; mi < 3; mi++) {
            int mult = mults[mi];
            string text;
            for (int r = 0; r < mult; r++) text += baseText;

            double d1 = measureAverageMicros([&]() { return naiveSearch(text, pat); }, ITER);
            double d2 = measureAverageMicros([&]() { return kmpSearch(text, pat); }, ITER);
            double d3 = measureAverageMicros([&]() { return bmSearch(text, pat); }, ITER);

            cout << mult << "x (" << toSymbols(text).size() << " символов, "
                 << text.size() << " байт) | " << d1 << " | " << d2 << " | " << d3 << endl;
        }
        cout << endl;
    }
}

// ПУНКТ 6: RLE-СЖАТИЕ 

// Цифры и '\' экранируются обратной косой чертой, чтобы счётчик повторов
// нельзя было спутать с символом строки. Для обычных букв формат прежний:
// "aaabbc" -> "a3b2c1".
string rleEncode(const string& s) {
    if (s.empty()) return "";
    vector<string> syms = toSymbols(s);
    string result;
    int count = 1;
    for (size_t i = 1; i <= syms.size(); i++) {
        if (i < syms.size() && syms[i] == syms[i - 1]) {
            count++;
        } else {
            const string& ch = syms[i - 1];
            if (ch.size() == 1 && (isDigit(ch[0]) || ch[0] == '\\')) result += '\\';
            result += ch;

            string num;
            int c = count;
            if (c == 0) {
                num = "0";
            } else {
                char buf[20];
                int pos = 0;
                while (c > 0) {
                    buf[pos++] = (char)('0' + c % 10);
                    c /= 10;
                }
                while (pos > 0) num += buf[--pos];
            }
            result += num;
            count = 1;
        }
    }
    return result;
}

string rleDecode(const string& s) {
    if (s.empty()) return "";
    vector<string> syms = toSymbols(s);
    string result;
    size_t i = 0;
    while (i < syms.size()) {
        string ch;
        if (syms[i] == "\\") {
            i++;
            if (i >= syms.size()) break; // некорректная строка
            ch = syms[i];
            i++;
        } else {
            ch = syms[i];
            i++;
        }

        int count = 0;
        bool hasDigits = false;
        while (i < syms.size() && syms[i].size() == 1 && isDigit(syms[i][0])) {
            count = count * 10 + (syms[i][0] - '0');
            hasDigits = true;
            i++;
        }
        if (!hasDigits) count = 1;
        for (int k = 0; k < count; k++) result += ch;
    }
    return result;
}

void taskRLE(const string& text) {
    cout << "6. RLE-сжатие строки:" << endl;
    cout << "Исходная строка: " << text << endl;

    string encoded = rleEncode(text);
    cout << "Сжатая (RLE):    " << encoded << endl;

    string decoded = rleDecode(encoded);
    cout << "Восстановленная: " << decoded << endl;

    bool ok = (decoded == text);
    cout << "Обратное преобразование корректно: " << (ok ? "ДА" : "НЕТ") << endl << endl;
}



int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    setlocale(LC_ALL, "C");
#else
    setlocale(LC_ALL, "C.UTF-8");
#endif

    string input;
    int choice;
    cout << "Выберите способ ввода:" << endl;
    cout << "1 - с клавиатуры" << endl;
    cout << "2 - из файла" << endl;
    cout << "Ваш выбор: ";
    cin >> choice;
    cin.ignore();

    if (choice == 1) {
        cout << "Введите последовательность слов (заканчивается точкой):" << endl;
        getline(cin, input);
    } else if (choice == 2) {
        string filename;
        cout << "Введите имя файла: ";
        getline(cin, filename);
        if (!readTextFile(filename, input)) {
            cout << "Ошибка открытия файла!" << endl;
            return 1;
        }
    } else {
        cout << "Неверный выбор способа ввода!" << endl;
        return 1;
    }

    // Убираем завершающую точку и пробелы после неё.
    while (!input.empty() &&
           (input[input.size() - 1] == '.' || isSpace(input[input.size() - 1]))) {
        input.erase(input.size() - 1);
    }

    string normalized = normalize(input);
    vector<string> words = splitWords(normalized);

    if (words.empty()) {
        cout << endl << "Последовательность не содержит слов." << endl;
        return 0;
    }

    cout << endl << "Нормализованная строка:" << endl;
    cout << normalized << "." << endl << endl;

    // Пункт 3: выборка слов.
    printReverse(words);
    printAlphabetical(words);
    printNoDigits(words);
    printRepeatedLetters(words);
    printFirstLetterRepeated(words);
    printGrouped(words);

    // Пункт 4: преобразование слов.
    taskFirstUpper(words);
    taskCountSymbols(words);
    taskRemoveChars(words);
    taskDigitsToLetters(words);
    taskMoveDigitsToEnd(words);
    taskVerticalChars(words);
    taskColumns(words);

    // Пункт 5: поиск подстроки тремя алгоритмами и сравнение скорости.
    taskSubstringSearch(normalized);

    // Образцы разной длины (1, 2 и 4 символа) из начала нормализованной строки.
    vector<string> patterns;
    vector<string> normSyms = toSymbols(normalized);
    const int patLens[] = {1, 2, 4};
    for (int li = 0; li < 3; li++) {
        int len = patLens[li];
        if ((int)normSyms.size() < len) continue;
        string p;
        for (int k = 0; k < len; k++) p += normSyms[k];
        patterns.push_back(p);
    }
    benchmarkSearch(normalized, patterns);

    // Пункт 6: RLE-сжатие.
    taskRLE(normalized);

    cout << "Пример из задания:" << endl;
    cout << "  rleEncode(\"aaabbc\") = " << rleEncode("aaabbc") << endl;
    cout << "  rleDecode(\"a3b2c1\") = " << rleDecode("a3b2c1") << endl;

    return 0;
}
