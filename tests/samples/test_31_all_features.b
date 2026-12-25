globalNumber: integer = 100;
globalFlag: boolean = true;
globalText: string = "B-Minor";
sum: function integer(a: integer, b: integer) = {
    result: integer = a + b;
    return result;
}
main: function integer() = {
    x: integer = 10;
    y: integer = 20;
    result: integer = 0;
    i: integer = 0;
    result = sum(x, y);
    if (result > 20 && globalFlag) {
        print "Success";
    } else {
        print "Failure";
    }
    for (i = 0; i < 5; i++) {
        result++;
    }
    return 0;
}
