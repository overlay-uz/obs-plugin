/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "index_page.hpp"

namespace overlay::pictures {

namespace {

std::string escaped(const std::string &text)
{
	std::string out;

	for (char each : text) {
		switch (each) {
		case '&':
			out += "&amp;";
			break;
		case '<':
			out += "&lt;";
			break;
		case '>':
			out += "&gt;";
			break;
		case '"':
			out += "&quot;";
			break;
		default:
			out += each;
		}
	}

	return out;
}

const char *language_title(const std::string &lang)
{
	if (lang == "ru") {
		return "Русский (OBS на русском)";
	}

	if (lang == "en") {
		return "English (OBS in English)";
	}

	return "Oʻzbekcha (слова дока от сервера, слова плагина — английские: у плагина нет файла uz)";
}

const char *PAGE_HEAD = R"(<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Родной док overlay.uz — картинки</title>
<style>
:root { color-scheme: dark; --bg: #13141a; --card: #1d1f26; --line: #323540; --text: #ebebeb; --muted: #999; }
body { margin: 0; padding: 24px 16px 64px; background: var(--bg); color: var(--text);
  font: 15px/1.5 system-ui, sans-serif; }
main { max-width: 1500px; margin: 0 auto; }
h1 { font-size: 24px; margin: 0 0 8px; }
h2 { font-size: 19px; margin: 40px 0 4px; }
h3 { font-size: 14px; margin: 20px 0 8px; color: var(--muted); font-weight: 600; }
p { margin: 0 0 8px; max-width: 70ch; }
.note { color: var(--muted); }
.row { display: flex; gap: 16px; overflow-x: auto; padding-bottom: 8px; align-items: flex-start; }
figure { margin: 0; flex: none; }
figure img { display: block; width: 320px; border: 1px solid var(--line); border-radius: 6px; background: var(--card); }
.wide { color: #e85e75; }
figcaption { font-size: 12px; color: var(--muted); margin-top: 4px; }
</style>
</head>
<body>
<main>
<h1>Родной док overlay.uz в OBS: как он выглядит</h1>
<p class="note">Это картинки, не OBS: окно Qt рисует те же виджеты плагина, что и в OBS, но в стиле, близком к теме Yami
(цвета и размеры Yami; без её значков). Виды берутся у настоящего строителя сервера на примерных данных. Ширина дока 320 px,
картинки в двойном разрешении. Настоящий вид проверяет только сборка под Windows и сам OBS.</p>
)";

} // namespace

const std::vector<std::string> &languages()
{
	static const std::vector<std::string> all = {"ru", "en", "uz"};

	return all;
}

std::string picture_name(const Scene &scene, const std::string &lang, const std::string &dock)
{
	return scene.name + "." + lang + "." + dock + ".png";
}

std::string index_html(const std::vector<Scene> &scenes, const std::map<std::string, int> &wide)
{
	std::string html = PAGE_HEAD;

	for (const Scene &scene : scenes) {
		html += "<section id=\"" + escaped(scene.name) + "\">\n<h2>" + escaped(scene.caption) + "</h2>\n";

		for (const std::string &lang : languages()) {
			html += std::string("<h3>") + language_title(lang) + "</h3>\n<div class=\"row\">\n";

			for (const std::string &dock : scene.docks) {
				std::string name = picture_name(scene, lang, dock);
				std::string file = escaped(name);
				auto over = wide.find(name);
				std::string mark = over == wide.end()
							   ? ""
							   : " — <b class=\"wide\">шире дока на " +
								     std::to_string(over->second) + " px</b>";

				html += "<figure><img src=\"" + file + "\" alt=\"" + file +
					"\" loading=\"lazy\"><figcaption>" + escaped(dock) + mark +
					"</figcaption></figure>\n";
			}

			html += "</div>\n";
		}

		html += "</section>\n";
	}

	return html + "</main>\n</body>\n</html>\n";
}

} // namespace overlay::pictures
