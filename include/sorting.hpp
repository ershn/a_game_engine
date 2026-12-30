#pragma once

#include <algorithm>
#include <iterator>

namespace Age::Core
{
template <std::random_access_iterator It>
void insertion_sort(It first, It last)
{
    for (std::iter_difference_t<It> i{1}; first + i < last; ++i)
    {
        std::iter_value_t<It> key{first[i]};
        std::iter_difference_t<It> j{i - 1};
        for (; j >= 0 && key < first[j]; --j)
            first[j + 1] = first[j];
        first[j + 1] = key;
    }
}

template <std::random_access_iterator It>
void selection_sort(It first, It last)
{
    for (std::iter_difference_t<It> i{0}; first + i < last - 1; ++i)
    {
        std::iter_difference_t<It> smallest_key_index{i};
        for (std::iter_difference_t<It> j{i + 1}; first + j < last; ++j)
        {
            if (first[j] < first[smallest_key_index])
                smallest_key_index = j;
        }
        std::iter_swap(first + i, first + smallest_key_index);
    }
}
} // namespace Age::Core
