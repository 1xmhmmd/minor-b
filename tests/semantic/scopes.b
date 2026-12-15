// Scope hierarchy, shadowing, forward references via prototypes, recursion.
count: integer = 10;
limit: integer = 5;

even: function boolean ( n: integer );      // prototype: allows the call in odd()

odd: function boolean ( n: integer ) = {
    if (n == 0) return false;
    return even(n - 1);                       // OK: declared above by the prototype
}

even: function boolean ( n: integer ) = {   // definition matches the prototype
    if (n == 0) return true;
    return odd(n - 1);
}

main: function integer () = {
    total: integer = 0;
    i: integer;
    for (i = 0; i < limit; i++) {
        count: integer = i * 2;               // warning: shadows the global 'count'
        total = total + count;                // refers to the INNER count
        {
            total: integer = 1;               // warning: shadows main's 'total'
            print total;
        }
    }
    print total, count, odd(7);               // the GLOBAL count again
    return 0;
}
