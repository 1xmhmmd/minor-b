// types.h - the Minor-B type system representation (phase 2).
//
// A Type is an immutable value shared through TypePtr. Every expression node in
// the AST gets one after type checking, every Symbol in the symbol table has one.
//
//   atomic   : integer, boolean, char, string, void
//   array    : array [N] <elem>     (N unknown for "array []" parameters)
//   function : function <ret> ( <param types> )
//   error    : produced after a semantic error; it is compatible with everything,
//              so ONE mistake does not cause a cascade of follow-up errors.
#pragma once
#include <memory>
#include <string>
#include <vector>

struct Type;
using TypePtr = std::shared_ptr<const Type>;

struct Type {
  enum class Kind { Integer, Boolean, Char, String, Void, Array, Function, Error };

  Kind kind = Kind::Error;
  TypePtr elem;                 // Array: element type
  long arraySize = -1;          // Array: declared size, -1 = unknown / "array []"
  TypePtr ret;                  // Function: return type
  std::vector<TypePtr> params;  // Function: parameter types, in order

  // ---- constructors (atomic types are shared singletons)
  static TypePtr integer();
  static TypePtr boolean();
  static TypePtr charT();
  static TypePtr string();
  static TypePtr voidT();
  static TypePtr error();
  static TypePtr array(TypePtr elem, long size = -1);
  static TypePtr function(TypePtr ret, std::vector<TypePtr> params);

  // ---- queries
  bool isError() const { return kind == Kind::Error; }
  bool isAtomic() const { return kind <= Kind::Void; }
  std::string str() const;      // "integer", "array [5] integer", "function integer (char, integer)"
};

// Structural equality. Array sizes are ignored ("array [] integer" parameter accepts
// "array [5] integer" argument, as in the book's B-Minor).  An error type equals anything.
bool sameType(const TypePtr& a, const TypePtr& b);
