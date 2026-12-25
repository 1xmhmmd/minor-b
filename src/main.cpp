// minorb - Minor-B lexer, parser and syntax highlighter (phase 1).
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include "ast.h"
#include "completion.h"
#include "highlighter.h"
#include "lexer.h"
#include "parser.h"
#include "resolver.h"
#include "symbol_table.h"
#include "type_checker.h"

static void usage() {
  std::cerr << "Usage: minorb [mode] [-o out] <file.b>\n"
               "  --ansi     colourised output for terminals (default)\n"
               "  --html     standalone HTML/CSS page\n"
               "  --tokens   print the token stream\n"
               "  --ast      print the abstract syntax tree\n"
               "  --check    print diagnostics only (to stdout)\n"
               "  --symbols  print the symbol table (scopes, symbols, references)\n"
               "  --complete <file.b> LINE:COL   auto-completion suggestions (name, kind, type)\n"
               "  --hover    <file.b> LINE:COL   information about the symbol at that position\n"
               "Exit status: 0 = no errors, 1 = lexical/syntax/semantic errors, 2 = usage / I/O error\n"
               "(--complete and --hover exit with 0 even when the file has errors)\n";
}

// "7:12" -> line 7, column 12 (both 1-based).
static bool parseCursor(const std::string& s, int& line, int& col) {
  size_t p = s.find(':');
  if (p == std::string::npos || p == 0 || p + 1 >= s.size()) return false;
  try {
    size_t n1 = 0, n2 = 0;
    line = std::stoi(s.substr(0, p), &n1);
    col = std::stoi(s.substr(p + 1), &n2);
    if (n1 != p || n2 != s.size() - p - 1) return false;
  } catch (...) {
    return false;
  }
  return line >= 1 && col >= 1;
}

int main(int argc, char** argv) {
  std::string mode = "--ansi", outPath;
  std::vector<std::string> positional;  // file name (and LINE:COL for --complete / --hover)
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--ansi" || a == "--html" || a == "--tokens" || a == "--ast" || a == "--check" ||
        a == "--symbols" || a == "--complete" || a == "--hover") mode = a;
    else if (a == "-o" && i + 1 < argc) outPath = argv[++i];
    else if (!a.empty() && a[0] == '-') { usage(); return 2; }
    else positional.push_back(a);
  }
  const bool cursorMode = mode == "--complete" || mode == "--hover";
  if (positional.empty() || (cursorMode && positional.size() != 2)) { usage(); return 2; }
  const std::string inPath = cursorMode ? positional[0] : positional.back();
  int cursorLine = 0, cursorCol = 0;
  if (cursorMode && !parseCursor(positional[1], cursorLine, cursorCol)) {
    std::cerr << "minorb: bad position '" << positional[1] << "' (expected LINE:COL, e.g. 7:12)\n";
    return 2;
  }

  std::ifstream in(inPath, std::ios::binary);
  if (!in) { std::cerr << "minorb: cannot open '" << inPath << "'\n"; return 2; }
  std::stringstream ss;
  ss << in.rdbuf();
  const std::string src = ss.str();
  const std::string file = inPath;

  // Pipeline: source -> Lexer -> Parser -> Resolver -> TypeChecker -> output
  Lexer lexer(src, &file);
  std::vector<Token> tokens = lexer.tokenize();
  Parser parser(tokens);
  std::unique_ptr<Program> ast = parser.parseProgram();

  // Phase 2: semantic analysis - symbol table + name resolution. It runs even when the
  // parser recovered from errors (ErrorNodes are skipped), so later code is still checked.
  SymbolTable symbols;
  Resolver resolver(symbols);
  resolver.run(ast.get());
  TypeChecker typeChecker(tokens);
  typeChecker.run(ast.get());

  // Phase 2, part 4: IntelliSense. Works on unfinished code: it uses the tokens and the
  // symbol table, and the diagnostics are not printed in these modes.
  if (cursorMode) {
    if (mode == "--complete") {
      for (const Suggestion& s : complete(symbols, tokens, cursorLine, cursorCol))
        std::cout << formatSuggestion(s) << "\n";
    } else {
      std::cout << hoverInfo(symbols, cursorLine, cursorCol);
    }
    return 0;
  }

  std::vector<Diagnostic> diags = lexer.diagnostics();
  diags.insert(diags.end(), parser.diagnostics().begin(), parser.diagnostics().end());
  diags.insert(diags.end(), resolver.diagnostics().begin(), resolver.diagnostics().end());
  diags.insert(diags.end(), typeChecker.diagnostics().begin(), typeChecker.diagnostics().end());
  std::stable_sort(diags.begin(), diags.end(), [](const Diagnostic& a, const Diagnostic& b) {
    return a.loc.line != b.loc.line ? a.loc.line < b.loc.line : a.loc.col < b.loc.col;
  });

  std::ostringstream out;
  if (mode == "--tokens") {
    for (const Token& t : tokens) {
      std::string lx;  // show whitespace control chars readably, keep everything else raw
      for (char c : t.lexeme) lx += c == '\n' ? "\\n" : c == '\r' ? "\\r" : c == '\t' ? "\\t" : std::string(1, c);
      out << t.loc.pos() << "\t" << tokTypeName(t.type) << "\t" << lx << "\n";
    }
  } else if (mode == "--symbols") {
    symbols.dump(out);
  } else if (mode == "--ast") {
    dumpAst(ast.get(), out);
  } else if (mode == "--html") {
    out << Highlighter(src, tokens, ast.get(), diags).html(file);
  } else if (mode == "--ansi") {
    out << Highlighter(src, tokens, ast.get(), diags).ansi();
  }

  std::ostream* dest = &std::cout;
  std::ofstream outFile;
  if (!outPath.empty()) {
    outFile.open(outPath, std::ios::binary);
    if (!outFile) { std::cerr << "minorb: cannot write '" << outPath << "'\n"; return 2; }
    dest = &outFile;
  }
  if (mode != "--check") *dest << out.str();

  std::ostream& dstream = (mode == "--check") ? std::cout : std::cerr;
  for (const Diagnostic& d : diags)
    dstream << d.loc.str() << ": " << severityName(d.severity) << " [" << d.phase << "]: " << d.message << "\n";
  bool hasError = false;  // warnings and infos do not make the compilation fail
  for (const Diagnostic& d : diags) hasError |= d.severity == Severity::Error;
  return hasError ? 1 : 0;
}
