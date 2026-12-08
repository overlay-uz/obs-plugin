/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "ready_gate.hpp"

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
 * Ворота загрузки: до `FINISHED_LOADING` и после `EXIT` выход эфира не спрашивается. Последний тест читает код
 * плагина: выходы и сервис интерфейса OBS зовёт только `frontend_gate.cpp`.
 */

namespace {

namespace fs = std::filesystem;

using overlay::frontend::EncoderAsk;
using overlay::frontend::MainEncoder;
using overlay::frontend::Moment;
using overlay::frontend::ReadyGate;

const char *const GATED_FILE = "frontend_gate.cpp";

/* Counted — спрос кодировщика, который считает, звали ли выход. */
struct Counted {
	int outputs = 0;
	EncoderAsk ask;
};

void prepare(Counted &counted, const std::string &output_id, const std::string &profile_word)
{
	counted.ask.output = [&counted, output_id] {
		counted.outputs++;

		return output_id;
	};
	counted.ask.profile = [profile_word] {
		return profile_word;
	};
}

std::string read_text(const fs::path &path)
{
	std::ifstream file(path);
	std::stringstream text;

	text << file.rdbuf();

	return text.str();
}

/* ungated — файлы плагина вне ворот, что зовут выходы или сервис интерфейса OBS. */
int ungated()
{
	const std::regex call(
		"obs_frontend_get_(streaming_output|recording_output|replay_buffer_output|streaming_service)\\s*\\(");
	const fs::path src = fs::path(OVERLAY_OBS_DIR).parent_path();
	int found = 0;

	for (const fs::directory_entry &entry : fs::recursive_directory_iterator(src)) {
		std::string extension = entry.path().extension().string();
		bool source = extension == ".cpp" || extension == ".hpp" || extension == ".h" || extension == ".c";
		std::string name = entry.path().filename().string();

		if (!entry.is_regular_file() || !source || name == GATED_FILE || name == "ready_gate_test.cpp") {
			continue;
		}

		if (std::regex_search(read_text(entry.path()), call)) {
			std::fprintf(stderr, "  %s asks OBS's outputs outside the ready gate\n",
				     entry.path().string().c_str());
			found++;
		}
	}

	return found;
}

} // namespace

OVERLAY_TEST(AClosedGateNeverRunsTheWork)
{
	ReadyGate gate;
	int asked = 0;
	std::function<int()> work = [&asked] {
		asked++;

		return 1;
	};

	int answer = gate.ask(work, 0);

	CHECK(!gate.open());
	CHECK(answer == 0);
	CHECK(asked == 0);
}

OVERLAY_TEST(TheGateOpensWhenOBSFinishesLoading)
{
	ReadyGate gate;
	int asked = 0;
	std::function<int()> work = [&asked] {
		asked++;

		return 1;
	};

	gate.take(Moment::Other);
	bool before = gate.open();

	gate.take(Moment::Loaded);
	int answer = gate.ask(work, 0);

	CHECK(!before);
	CHECK(gate.open());
	CHECK(answer == 1);
	CHECK(asked == 1);
}

OVERLAY_TEST(TheGateClosesForGoodOnExit)
{
	ReadyGate gate;

	gate.take(Moment::Loaded);
	gate.take(Moment::Exiting);
	gate.take(Moment::Loaded);

	CHECK(!gate.open());
}

OVERLAY_TEST(BeforeLoadingTheEncoderComesFromTheProfileAlone)
{
	ReadyGate gate;
	Counted counted;

	prepare(counted, "jim_nvenc", "x264");

	MainEncoder encoder = overlay::frontend::main_encoder(gate, counted.ask);

	CHECK(counted.outputs == 0);
	CHECK(encoder == MainEncoder::Software);
}

OVERLAY_TEST(AfterLoadingTheOutputsEncoderWins)
{
	ReadyGate gate;
	Counted counted;

	prepare(counted, "jim_nvenc", "x264");
	gate.take(Moment::Loaded);

	MainEncoder encoder = overlay::frontend::main_encoder(gate, counted.ask);

	CHECK(counted.outputs == 1);
	CHECK(encoder == MainEncoder::Hardware);
}

OVERLAY_TEST(AnEncoderWithoutOutputOrProfileIsUnknown)
{
	ReadyGate gate;
	Counted counted;

	prepare(counted, "", "");
	gate.take(Moment::Loaded);

	MainEncoder encoder = overlay::frontend::main_encoder(gate, counted.ask);

	CHECK(encoder == MainEncoder::Unknown);
}

OVERLAY_TEST(TheOwnPictureWaitsForLoadingAndAGraphicsCard)
{
	ReadyGate gate;

	bool before = overlay::frontend::picture_allowed(gate, MainEncoder::Hardware);

	gate.take(Moment::Loaded);

	CHECK(!before);
	CHECK(overlay::frontend::picture_allowed(gate, MainEncoder::Hardware));
	CHECK(!overlay::frontend::picture_allowed(gate, MainEncoder::Unknown));
	CHECK(!overlay::frontend::picture_allowed(gate, MainEncoder::Software));
}

OVERLAY_TEST(OnlyTheGateAsksOBSForItsOutputs)
{
	const fs::path gated = fs::path(OVERLAY_OBS_DIR) / GATED_FILE;

	CHECK(fs::exists(gated));
	CHECK(ungated() == 0);
}
