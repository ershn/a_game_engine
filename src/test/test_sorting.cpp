#include <algorithm>
#include <vector>

#include "lib/doctest.h"
#include "sorting.hpp"

using namespace Age;

TEST_CASE_TEMPLATE("base case", T, int[], std::vector<int>)
{
    T sequence{64, 34, 25, 12, 22, 11, 90};
    T expected{11, 12, 22, 25, 34, 64, 90};

    SUBCASE("insertion sort")
    {
        Core::insertion_sort(std::begin(sequence), std::end(sequence));
        CHECK(std::equal(std::begin(sequence), std::end(sequence), std::begin(expected)));
    }

    SUBCASE("selection sort")
    {
        Core::selection_sort(std::begin(sequence), std::end(sequence));
        CHECK(std::equal(std::begin(sequence), std::end(sequence), std::begin(expected)));
    }
}

TEST_CASE_TEMPLATE("already sorted sequence", T, int[], std::vector<int>)
{
    T sequence{1, 2, 3, 4, 5};
    T expected{1, 2, 3, 4, 5};

    SUBCASE("insertion sort")
    {
        Core::insertion_sort(std::begin(sequence), std::end(sequence));
        CHECK(std::equal(std::begin(sequence), std::end(sequence), std::begin(expected)));
    }

    SUBCASE("selection sort")
    {
        Core::selection_sort(std::begin(sequence), std::end(sequence));
        CHECK(std::equal(std::begin(sequence), std::end(sequence), std::begin(expected)));
    }
}

TEST_CASE_TEMPLATE("reverse sorted sequence", T, int[], std::vector<int>)
{
    T sequence{5, 4, 3, 2, 1};
    T expected{1, 2, 3, 4, 5};

    SUBCASE("insertion sort")
    {
        Core::insertion_sort(std::begin(sequence), std::end(sequence));
        CHECK(std::equal(std::begin(sequence), std::end(sequence), std::begin(expected)));
    }

    SUBCASE("selection sort")
    {
        Core::selection_sort(std::begin(sequence), std::end(sequence));
        CHECK(std::equal(std::begin(sequence), std::end(sequence), std::begin(expected)));
    }
}

TEST_CASE_TEMPLATE("single element sequence", T, int[], std::vector<int>)
{
    T sequence{42};
    T expected{42};

    SUBCASE("insertion sort")
    {
        Core::insertion_sort(std::begin(sequence), std::end(sequence));
        CHECK(sequence[0] == expected[0]);
    }

    SUBCASE("selection sort")
    {
        Core::selection_sort(std::begin(sequence), std::end(sequence));
        CHECK(sequence[0] == expected[0]);
    }
}

TEST_CASE_TEMPLATE("sequence containing duplicates", T, int[], std::vector<int>)
{
    T sequence{5, 2, 8, 2, 9, 1, 5, 5};
    T expected{1, 2, 2, 5, 5, 5, 8, 9};

    SUBCASE("insertion sort")
    {
        Core::insertion_sort(std::begin(sequence), std::end(sequence));
        CHECK(std::equal(std::begin(sequence), std::end(sequence), std::begin(expected)));
    }

    SUBCASE("selection sort")
    {
        Core::selection_sort(std::begin(sequence), std::end(sequence));
        CHECK(std::equal(std::begin(sequence), std::end(sequence), std::begin(expected)));
    }
}
