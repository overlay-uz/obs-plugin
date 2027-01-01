/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "run_mark.hpp"

#include <string>

#include "testing.hpp"

namespace {

using overlay::run::Facts;
using overlay::run::Mark;
using overlay::run::Stage;

Facts facts_of(const std::string &plugin)
{
	Facts facts;

	facts.plugin = plugin;
	facts.obs = "33.0.3";
	facts.os = "winnt 10.0.26100";

	return facts;
}

/* previous_at — прошлый запуск той же версии оборвался на этапе `stage` с `failed` обрывами до него. */
Mark previous_at(Stage stage, int failed)
{
	Mark mark;

	mark.facts = facts_of("0.9.0");
	mark.stage = stage;
	mark.failed_starts = failed;

	return mark;
}

/* crashed_starts — запуски версии 0.9.0, каждый обрывается на `stage`; последний только начат. */
Mark crashed_starts(Stage stage, int count)
{
	std::optional<Mark> previous;
	Mark mark;

	for (int i = 0; i < count; i++) {
		mark = overlay::run::begin(previous, facts_of("0.9.0"));
		mark = overlay::run::reach(mark, stage);
		previous = mark;
	}

	return overlay::run::begin(previous, facts_of("0.9.0"));
}

} // namespace

OVERLAY_TEST(FirstStartEverIsNormal)
{
	Mark mark = overlay::run::begin(std::nullopt, facts_of("0.9.0"));

	CHECK(mark.stage == Stage::Load);
	CHECK(mark.failed_starts == 0);
	CHECK(!mark.safe);
	CHECK(mark.facts.plugin == "0.9.0");
	CHECK(mark.facts.obs == "33.0.3");
}

OVERLAY_TEST(CrashDuringLoadCountsAFailedStart)
{
	Mark mark = overlay::run::begin(previous_at(Stage::Load, 0), facts_of("0.9.0"));

	CHECK(mark.failed_starts == 1);
}

OVERLAY_TEST(CrashDuringPostLoadCountsAFailedStart)
{
	Mark mark = overlay::run::begin(previous_at(Stage::PostLoad, 0), facts_of("0.9.0"));

	CHECK(mark.failed_starts == 1);
}

OVERLAY_TEST(CrashAfterReadyIsNotAFailedStart)
{
	Mark after_ready = overlay::run::begin(previous_at(Stage::Ready, 1), facts_of("0.9.0"));
	Mark after_exit = overlay::run::begin(previous_at(Stage::Exiting, 1), facts_of("0.9.0"));
	Mark after_clean = overlay::run::begin(previous_at(Stage::Clean, 1), facts_of("0.9.0"));

	CHECK(after_ready.failed_starts == 1);
	CHECK(after_exit.failed_starts == 1);
	CHECK(after_clean.failed_starts == 1);
}

OVERLAY_TEST(CrashOfAnotherVersionIsNotCounted)
{
	Mark mark = overlay::run::begin(previous_at(Stage::PostLoad, 1), facts_of("0.9.1"));

	CHECK(mark.failed_starts == 0);
	CHECK(!mark.safe);
	CHECK(mark.facts.plugin == "0.9.1");
}

OVERLAY_TEST(NewVersionLeavesSafeStart)
{
	Mark mark = overlay::run::begin(previous_at(Stage::Ready, 5), facts_of("0.9.1"));

	CHECK(mark.failed_starts == 0);
	CHECK(!mark.safe);
}

OVERLAY_TEST(NewObsVersionLeavesSafeStart)
{
	Facts updated = facts_of("0.9.0");

	updated.obs = "33.0.4";

	Mark mark = overlay::run::begin(previous_at(Stage::Ready, 5), updated);

	CHECK(mark.failed_starts == 0);
	CHECK(!mark.safe);
	CHECK(mark.facts.obs == "33.0.4");
}

OVERLAY_TEST(CrashUnderAnotherObsVersionIsNotCounted)
{
	Facts updated = facts_of("0.9.0");

	updated.obs = "33.0.4";

	Mark mark = overlay::run::begin(previous_at(Stage::PostLoad, 1), updated);

	CHECK(mark.failed_starts == 0);
}

OVERLAY_TEST(NormalStartThatReachesReadyResetsTheCounter)
{
	Mark mark = overlay::run::begin(previous_at(Stage::Load, 0), facts_of("0.9.0"));

	mark = overlay::run::reach(mark, Stage::PostLoad);
	mark = overlay::run::reach(mark, Stage::Ready);

	CHECK(mark.stage == Stage::Ready);
	CHECK(mark.failed_starts == 0);
}

OVERLAY_TEST(PostLoadKeepsTheCounter)
{
	Mark mark = overlay::run::begin(previous_at(Stage::Load, 0), facts_of("0.9.0"));

	mark = overlay::run::reach(mark, Stage::PostLoad);

	CHECK(mark.stage == Stage::PostLoad);
	CHECK(mark.failed_starts == 1);
}

OVERLAY_TEST(OneFailedStartIsStillNormal)
{
	Mark mark = crashed_starts(Stage::PostLoad, 1);

	CHECK(mark.failed_starts == 1);
	CHECK(!mark.safe);
}

OVERLAY_TEST(TwoFailedStartsStartSafely)
{
	Mark mark = crashed_starts(Stage::PostLoad, 2);

	CHECK(mark.failed_starts == 2);
	CHECK(mark.safe);
}

OVERLAY_TEST(SafeStartThatReachesReadyStaysSafe)
{
	Mark mark = crashed_starts(Stage::Load, 2);

	mark = overlay::run::reach(mark, Stage::PostLoad);
	mark = overlay::run::reach(mark, Stage::Ready);
	mark = overlay::run::reach(mark, Stage::Exiting);
	mark = overlay::run::reach(mark, Stage::Clean);

	Mark next = overlay::run::begin(mark, facts_of("0.9.0"));

	CHECK(next.failed_starts == 2);
	CHECK(next.safe);
}

OVERLAY_TEST(TryAgainMakesTheNextStartNormal)
{
	Mark mark = crashed_starts(Stage::Load, 2);

	mark = overlay::run::reach(mark, Stage::PostLoad);
	mark = overlay::run::reach(mark, Stage::Ready);
	mark = overlay::run::try_again(mark);

	CHECK(mark.failed_starts == 0);
	CHECK(mark.stage == Stage::Ready);

	mark = overlay::run::reach(mark, Stage::Exiting);
	mark = overlay::run::reach(mark, Stage::Clean);

	Mark next = overlay::run::begin(mark, facts_of("0.9.0"));

	CHECK(next.failed_starts == 0);
	CHECK(!next.safe);
}

OVERLAY_TEST(TheCounterStopsAtItsCap)
{
	Mark mark = overlay::run::begin(previous_at(Stage::Load, overlay::run::FAILED_STARTS_CAP), facts_of("0.9.0"));

	CHECK(mark.failed_starts == overlay::run::FAILED_STARTS_CAP);
	CHECK(mark.safe);
}

OVERLAY_TEST(MarkSurvivesItsFile)
{
	Mark mark = crashed_starts(Stage::PostLoad, 2);

	mark = overlay::run::reach(mark, Stage::PostLoad);

	std::optional<Mark> read = overlay::run::parse_mark(overlay::run::mark_text(mark));

	CHECK(read.has_value());
	CHECK(read.has_value() && read->facts.plugin == "0.9.0");
	CHECK(read.has_value() && read->facts.obs == "33.0.3");
	CHECK(read.has_value() && read->facts.os == "winnt 10.0.26100");
	CHECK(read.has_value() && read->stage == Stage::PostLoad);
	CHECK(read.has_value() && read->failed_starts == 2);
	CHECK(read.has_value() && read->safe);
}

OVERLAY_TEST(EveryStageSurvivesItsFile)
{
	for (Stage stage : {Stage::Load, Stage::PostLoad, Stage::Ready, Stage::Exiting, Stage::Clean}) {
		Mark mark = previous_at(stage, 0);
		std::optional<Mark> read = overlay::run::parse_mark(overlay::run::mark_text(mark));

		CHECK(read.has_value() && read->stage == stage);
	}
}

OVERLAY_TEST(StagesHaveTheirFileNames)
{
	CHECK(std::string(overlay::run::stage_name(Stage::Load)) == "load");
	CHECK(std::string(overlay::run::stage_name(Stage::PostLoad)) == "post_load");
	CHECK(std::string(overlay::run::stage_name(Stage::Ready)) == "ready");
	CHECK(std::string(overlay::run::stage_name(Stage::Exiting)) == "exiting");
	CHECK(std::string(overlay::run::stage_name(Stage::Clean)) == "clean");
}

OVERLAY_TEST(MissingMarkStartsNormally)
{
	std::optional<Mark> read = overlay::run::parse_mark("");
	Mark mark = overlay::run::begin(read, facts_of("0.9.0"));

	CHECK(!read.has_value());
	CHECK(mark.failed_starts == 0);
	CHECK(!mark.safe);
}

OVERLAY_TEST(CorruptMarkStartsNormally)
{
	const char *texts[] = {
		"{",
		"null",
		"[1, 2]",
		"\"post_load\"",
		"{\"plugin\": \"0.9.0\", \"obs\": \"33.0.3\", \"stage\": \"post_load\"}",
		"{\"plugin\": \"0.9.0\", \"obs\": \"33.0.3\", \"stage\": \"lunch\", \"failedStarts\": 5}",
		"{\"plugin\": \"0.9.0\", \"obs\": \"33.0.3\", \"stage\": 1, \"failedStarts\": 5}",
		"{\"plugin\": 9, \"obs\": \"33.0.3\", \"stage\": \"post_load\", \"failedStarts\": 5}",
		"{\"plugin\": \"0.9.0\", \"obs\": \"33.0.3\", \"stage\": \"post_load\", \"failedStarts\": \"5\"}",
		"{\"plugin\": \"0.9.0\", \"obs\": \"33.0.3\", \"stage\": \"post_load\", \"failedStarts\": -3}",
		"{\"plugin\": \"0.9.0\", \"obs\": \"33.0.3\", \"stage\": \"post_load\", \"failedStarts\": 1e300}",
		"{\"plugin\": \"0.9.0\", \"obs\": \"33.0.3\", \"stage\": \"post_load\", \"failedStarts\": 100000}",
		"{\"plugin\": \"0.9.0\", \"stage\": \"post_load\", \"failedStarts\": 5}",
		"\xff\xfe garbage",
	};

	for (const char *text : texts) {
		std::optional<Mark> read = overlay::run::parse_mark(text);
		Mark mark = overlay::run::begin(read, facts_of("0.9.0"));

		CHECK(!read.has_value());
		CHECK(mark.failed_starts == 0);
		CHECK(!mark.safe);
	}
}

OVERLAY_TEST(MarkWithoutTheSystemStillCounts)
{
	std::optional<Mark> read = overlay::run::parse_mark(
		"{\"plugin\": \"0.9.0\", \"obs\": \"33.0.3\", \"stage\": \"post_load\", \"failedStarts\": 1}");
	Mark mark = overlay::run::begin(read, facts_of("0.9.0"));

	CHECK(read.has_value());
	CHECK(mark.failed_starts == 2);
	CHECK(mark.safe);
}
