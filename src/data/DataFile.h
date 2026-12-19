#pragma once

#include <string>
#include <vector>

// Reader for the game's plain-text data files:
// one record per line, "keyword value value ...", '#' starts a comment.
struct DataLine {
    int number = 0;                   // line number in the file, for error messages
    std::vector<std::string> tokens;  // tokens[0] is the keyword
};

bool readDataFile(const std::string& path, std::vector<DataLine>& lines, std::string& error);

// "Aston_Martin" -> "Aston Martin"
std::string displayName(const std::string& token);

bool parseInt(const std::string& token, int& out);
bool parseDouble(const std::string& token, double& out);

// "monza.txt line 12: <message>"
std::string lineError(const std::string& path, const DataLine& line, const std::string& message);
