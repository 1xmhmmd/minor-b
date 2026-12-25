/* @hover 5:16 */
limit: integer = 10;

check: function boolean (v: integer) = {
    return v < limit;
}
