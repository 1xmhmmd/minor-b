/* @complete 6:5 */
g: integer = 100;

calc: function integer (a: integer, b: integer) = {
    total: integer = a + b;
    
    return total;
}

main: function integer () = {
    return calc(1, 2);
}
