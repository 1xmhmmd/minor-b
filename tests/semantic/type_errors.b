choose: function integer (n: integer, flag: boolean) = {
    if (n) return 1;
    return flag;
}

main: function integer () = {
    x: integer = true;
    ok: boolean = 5;
    data: array [2] integer = {1, false};
    bad: integer = {1, 2};
    tooBig: integer = 9223372036854775808;
    x = "text";
    choose = 1;
    x = true + 1;
    ok = !1;
    if (x) print x;
    for (; 3; ) print "loop";
    x = 'a' < 'b';
    x = data[true];
    x = "text"[0];
    x = choose(true, 1, 3);
    return false;
}
