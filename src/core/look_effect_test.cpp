/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

#include "testing.hpp"

#ifndef OVERLAY_OBS_DIR
#define OVERLAY_OBS_DIR "../obs"
#endif

/*
 * Эффект фильтра камеры читается как текст: OBS собирает его только у себя, а видеокарты у тестов нет. Каждая техника
 * отдаёт цвет через `finished`, который масштабирует его альфой входа (вырезанная маской часть остаётся пустой), и
 * ни одно имя не совпадает со встроенным или занятым словом HLSL и GLSL, на котором D3D11 или OpenGL споткнулись бы.
 */

namespace {

namespace fs = std::filesystem;

const char *const TAKEN_NAMES[] = {"noise", "line",   "offset",  "sample", "filter",  "input",  "output",
				   "point", "linear", "texture", "buffer", "precise", "shared", "half"};

std::string effect_text()
{
	fs::path plugin = fs::path(OVERLAY_OBS_DIR).lexically_normal().parent_path().parent_path();
	std::ifstream file(plugin / "data" / "effects" / "overlay-look.effect");
	std::stringstream text;

	text << file.rdbuf();

	return text.str();
}

/* body_of — тело функции от её заголовка до закрывающей скобки в первой колонке; нет — пусто. */
std::string body_of(const std::string &text, const std::string &head)
{
	size_t start = text.find(head);

	if (start == std::string::npos) {
		return "";
	}

	size_t end = text.find("\n}\n", start);

	return text.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

} // namespace

OVERLAY_TEST(EveryTechniqueGivesItsColourThroughTheAlphaOfTheInput)
{
	std::string text = effect_text();
	std::string finished = body_of(text, "float4 finished(");

	CHECK(finished.find("to_linear(mixed) * alpha, alpha)") != std::string::npos);

	for (const char *shader : {"PSGrade", "PSVhs", "PSNight", "PSScan"}) {
		std::string body = body_of(text, std::string("float4 ") + shader + "(");
		size_t last = body.rfind("return");
		std::string end = last == std::string::npos ? "" : body.substr(last);

		CHECK(!body.empty());
		CHECK(body.find("float alpha = image.Sample(textureSampler, v_in.uv).a;") != std::string::npos);
		CHECK(end.find("return finished(") == 0);
		CHECK(end.find(", alpha);") != std::string::npos);
	}
}

OVERLAY_TEST(TheEffectNamesNothingThatHlslOrGlslTake)
{
	std::string text = effect_text();

	for (const char *name : TAKEN_NAMES) {
		const std::regex declared("(float[234]?|VertData)\\s+" + std::string(name) + "\\b");

		if (std::regex_search(text, declared)) {
			std::fprintf(stderr, "  overlay-look.effect declares %s\n", name);
		}

		CHECK(!std::regex_search(text, declared));
	}
}
