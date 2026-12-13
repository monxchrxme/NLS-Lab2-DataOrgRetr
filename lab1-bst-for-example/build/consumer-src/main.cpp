#include <tree_lab/ordered_set.hpp>
int extra();
int main() {
    OrderedSet<int> a{1, 2}, b{2, 3};
    return ((a | b).size() == 3 && extra() == 1) ? 0 : 1;
}
