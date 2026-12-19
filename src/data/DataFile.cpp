#include "data/DataFile.h"

#include <fstream>
#include <sstream>

bool readDataFile(const std::string& path, std::vector<DataLine>& lines, std::string& error) {
    std::ifstream in(path);
    if (!in) {
        error = "cannot open " + path;
        return false;
    }
    std::string text;
    int number = 0;
    while (std::getline(in, text)) {
        ++number;
        const size_t hash = text.find('#');
        if (hash != std::string::npos) text.erase(hash);

        DataLine line;
        line.number = number;
        std::istringstream words(text);
        std::string word;
        while (words >> word) line.tokens.push_back(word);
        if (!line.tokens.empty()) lines.push_back(line);
    }
    return true;
}

std::string displayName(const std::string& token) {
    std::string name = token;
    for (char& c : name) {
        if (c == '_') c = ' ';
    }
    return name;
}

bool parseInt(const std::string& token, int& out) {
    try {
        size_t used = 0;
        out = std::stoi(token, &used);
        return used == token.size();
    } catch (...) {
        return false;
    }
}

bool parseDouble(const std::string& token, double& out) {
    try {
        size_t used = 0;
        out = std::stod(token, &used);
        return used == token.size();
    } catch (...) {
        return false;
    }
}

std::string lineError(const std::string& path, const DataLine& line, const std::string& message) {
    return path + " line " + std::to_string(line.number) + ": " + message;
}
