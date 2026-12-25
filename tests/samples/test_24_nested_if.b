main: function integer() = {
    x: integer = 10;
    if (x > 5) {
        if (x < 20) {
            x = 15;
        } else {
            x = 0;
        }
    } else {
        x = -1;
    }
    return x;
}
