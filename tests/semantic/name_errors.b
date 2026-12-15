// Every name-resolution error and warning of the phase-2 specification.
x: integer = 1;
x: boolean = true;                    // error: duplicate declaration (same scope)

g: function integer ( a: integer );
g: function integer ( a: char ) = {   // error: does not match the prototype
    return 0;
}

h: function void () = { return; }
h: function void () = { return; }     // error: redefinition

early: function integer () = {
    return late() + later;            // errors: call before declaration, global used too early
}
late: function integer () = { return 1; }
later: integer = 2;

main: function integer ( p: integer, p: integer ) = {   // error: duplicate parameter
    y: integer;
    z: integer;                       // info: never read
    p: integer = 3;                   // error: duplicate of the parameter (same scope)
    print y;                          // warning: used before initialization
    y = 5;
    print y + w;                      // error: undefined symbol 'w'
    undefinedFn(1);                   // error: undefined function
    y(2);                             // error: y is a variable, not a function
    return 0;
}
