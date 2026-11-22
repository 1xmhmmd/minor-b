#include "ast.h"

std::string escapeForDisplay(const std::string& s) {
  std::string out;
  for (char c : s) {
    if (c == '\n') out += "\\n";
    else if (c == '\0') out += "\\0";
    else if (c == '"') out += "\\\"";
    else if (c == '\\') out += "\\\\";
    else out += c;
  }
  return out;
}

static void dumpRec(const Node* n, const std::string& role, int depth, std::ostream& os) {
  os << std::string(depth * 2, ' ');
  if (!role.empty()) os << role << ": ";
  os << n->label() << "\n";
  Children ch;
  n->children(ch);
  for (auto& [r, c] : ch) dumpRec(c, r, depth + 1, os);
}

void dumpAst(const Node* n, std::ostream& os) { dumpRec(n, "", 0, os); }
