#include "types.h"

namespace {
TypePtr make(Type::Kind k) {
  auto t = std::make_shared<Type>();
  t->kind = k;
  return t;
}
}  // namespace

TypePtr Type::integer() { static TypePtr t = make(Kind::Integer); return t; }
TypePtr Type::boolean() { static TypePtr t = make(Kind::Boolean); return t; }
TypePtr Type::charT()   { static TypePtr t = make(Kind::Char);    return t; }
TypePtr Type::string()  { static TypePtr t = make(Kind::String);  return t; }
TypePtr Type::voidT()   { static TypePtr t = make(Kind::Void);    return t; }
TypePtr Type::error()   { static TypePtr t = make(Kind::Error);   return t; }

TypePtr Type::array(TypePtr elem, long size) {
  auto t = std::make_shared<Type>();
  t->kind = Kind::Array;
  t->elem = std::move(elem);
  t->arraySize = size;
  return t;
}

TypePtr Type::function(TypePtr ret, std::vector<TypePtr> params) {
  auto t = std::make_shared<Type>();
  t->kind = Kind::Function;
  t->ret = std::move(ret);
  t->params = std::move(params);
  return t;
}

std::string Type::str() const {
  switch (kind) {
    case Kind::Integer: return "integer";
    case Kind::Boolean: return "boolean";
    case Kind::Char:    return "char";
    case Kind::String:  return "string";
    case Kind::Void:    return "void";
    case Kind::Error:   return "<error>";
    case Kind::Array:
      return "array [" + (arraySize >= 0 ? std::to_string(arraySize) : std::string()) + "] " +
             (elem ? elem->str() : "<error>");
    case Kind::Function: {
      std::string s = "function " + (ret ? ret->str() : "<error>") + " (";
      for (size_t i = 0; i < params.size(); i++) s += (i ? ", " : "") + params[i]->str();
      return s + ")";
    }
  }
  return "?";
}

bool sameType(const TypePtr& a, const TypePtr& b) {
  if (!a || !b || a->isError() || b->isError()) return true;  // never cascade
  if (a->kind != b->kind) return false;
  switch (a->kind) {
    case Type::Kind::Array:
      return sameType(a->elem, b->elem);
    case Type::Kind::Function:
      if (!sameType(a->ret, b->ret) || a->params.size() != b->params.size()) return false;
      for (size_t i = 0; i < a->params.size(); i++)
        if (!sameType(a->params[i], b->params[i])) return false;
      return true;
    default:
      return true;
  }
}
