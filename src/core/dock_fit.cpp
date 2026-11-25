/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_fit.hpp"

#include <algorithm>

namespace overlay::dock {

int fit_columns(const FitInput &input)
{
	int declared = std::max(1, input.declared);

	if (input.widest <= 0) {
		return declared;
	}

	int fitting = std::clamp((input.width + input.gap) / (input.widest + input.gap), 1, declared);

	if (input.count <= 0) {
		return fitting;
	}

	return rows_for(input.count, rows_for(input.count, fitting));
}

int rows_for(int count, int columns)
{
	if (count <= 0) {
		return 0;
	}

	int across = std::max(1, columns);

	return (count + across - 1) / across;
}

std::vector<int> flow_lines(const FlowInput &input)
{
	std::vector<int> lines;
	int line = 0;
	int used = 0;

	for (int width : input.widths) {
		bool first = used == 0;
		int needed = first ? width : used + input.gap + width;

		if (!first && needed > input.width) {
			line++;
			needed = width;
		}

		lines.push_back(line);
		used = needed;
	}

	return lines;
}

} // namespace overlay::dock
