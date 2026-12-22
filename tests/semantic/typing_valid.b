sum: function integer (a: integer, b: integer) = {
    return a + b;
}

main: function integer () = {
    values: array [3] integer = {1, 2, 3};
    minValue: integer = -9223372036854775808;
    print minValue;
    flag: boolean = values[0] < values[1] || false;
    n: integer = sum(values[0], values[2]);
    if (flag && n > 0) {
        n++;
    }
    return n;
}
