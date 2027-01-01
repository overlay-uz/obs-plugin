/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_plan.hpp"

#include <algorithm>
#include <climits>

namespace overlay::clip::mp4 {

namespace {

const long long MOVIE_SCALE_MIN = 10'000; // пустота перед звуком округляется до такта фильма: не грубее 0,1 мс

/* Span — отрезок показа в тактах дорожки, от начала файла. */
struct Span {
	long long from = 0;
	long long to = 0;
};

/* clamp_window — окно в пределах суток: дальше его умножают на шкалы. */
Span clamp_window(const Window &window)
{
	const long long day = DAY_SECONDS * 1000;
	long long ms = std::clamp(window.ms, 0LL, day);
	long long from = std::clamp(window.from_ms, -day, day);

	return {std::max(from, 0LL), from + ms};
}

/* first_at — самый ранний показ дорожки. */
long long first_at(const Track &track)
{
	long long first = LLONG_MAX;

	for (const Sample &sample : track.samples) {
		first = std::min(first, at_of(track, sample));
	}

	return first;
}

/* key_before — ключевой кадр, показанный последним не позже `ms`; нет его — число кадров. */
size_t key_before(const Track &track, long long ms)
{
	long long limit = std::max(ms * track.scale, first_at(track) * 1000);
	size_t found = track.samples.size();

	for (size_t i = 0; i < track.samples.size(); i++) {
		bool fits = track.samples[i].key && at_of(track, track.samples[i]) * 1000 <= limit;

		if (fits && (found == track.samples.size() ||
			     at_of(track, track.samples[i]) >= at_of(track, track.samples[found]))) {
			found = i;
		}
	}

	return found;
}

/* Shown — показанные кадры картинки: отрезок показа и последний из них по декодированию. */
struct Shown {
	Span span;
	size_t last = 0;
};

/* shown_until — кадры от `key`, чей показ начался раньше `ms`; ни одного — отрезок пуст. */
Shown shown_until(const Track &track, size_t key, long long ms)
{
	Shown shown;
	long long from = at_of(track, track.samples[key]);
	long long latest = from - 1; // показ последнего кадра
	long long next = LLONG_MAX;  // показ кадра за ним: до него последний и виден

	for (size_t i = key; i < track.samples.size(); i++) {
		long long at = at_of(track, track.samples[i]);

		if (at >= from && at * 1000 < ms * track.scale && at < track.end) {
			shown.last = i;
			latest = std::max(latest, at);
		}
	}

	for (const Sample &sample : track.samples) {
		if (at_of(track, sample) > latest) {
			next = std::min(next, at_of(track, sample));
		}
	}

	shown.span = {from, latest < from ? from : std::min(next, track.end)};

	return shown;
}

/* Rows — кадры дорожки по порядку декодирования, обе границы внутри. */
struct Rows {
	size_t first = 0;
	size_t last = 0;
};

/* take — кадры `rows` без тех, что показаны раньше `from`; первый из них декодируется в нуле. */
Part take(const Track &track, const Rows &rows, long long from)
{
	Part part;

	part.track = &track;

	for (size_t i = rows.first; i <= rows.last; i++) {
		if (at_of(track, track.samples[i]) >= from) {
			part.samples.push_back(track.samples[i]);
		}
	}

	for (size_t i = 0; i + 1 < part.samples.size(); i++) {
		part.samples[i].duration = static_cast<uint32_t>(part.samples[i + 1].dts - part.samples[i].dts);
	}

	return part;
}

/* aim — правка начинает показ с такта `at` исходника; такт до нуля поднимает сдвиги всех кадров. */
void aim(Part &part, long long at)
{
	part.media = at + part.track->origin - part.samples.front().dts;

	if (part.media >= 0) {
		return;
	}

	for (Sample &sample : part.samples) {
		sample.shift -= part.media;
	}

	part.media = 0;
}

/* sound_part — звук отрезка `shown` (такты звука); весь отрезок без звука — пусто. */
std::optional<Part> sound_part(const Track &track, const Span &shown, uint32_t movie_scale)
{
	const Samples &samples = track.samples;
	long long to = std::min(shown.to, track.end);
	Rows heard = {samples.size(), 0};

	for (size_t i = 0; i < samples.size(); i++) {
		long long at = at_of(track, samples[i]);

		if (at + samples[i].duration > shown.from && at < to) {
			heard.first = std::min(heard.first, i);
			heard.last = i;
		}
	}

	if (heard.first == samples.size() || to <= shown.from) {
		return std::nullopt;
	}

	long long begin = std::max(shown.from, at_of(track, samples[heard.first]));
	long long finish = std::min(to, at_of(track, samples[heard.last]) + samples[heard.last].duration);

	heard.first -= heard.first > 0 ? 1 : 0;

	Part part = take(track, heard, LLONG_MIN);

	aim(part, begin);
	part.empty = rescale(begin - shown.from, track.scale, movie_scale);
	part.length = rescale(finish - begin, track.scale, movie_scale);

	return part;
}

/* next_part — дорожка, чей следующий кадр лежит в исходнике раньше; кадры кончились — число дорожек. */
size_t next_part(const Plan &plan, const std::vector<size_t> &taken)
{
	size_t pick = plan.parts.size();
	uint64_t offset = UINT64_MAX;

	for (size_t i = 0; i < plan.parts.size(); i++) {
		const Samples &samples = plan.parts[i].samples;

		if (taken[i] < samples.size() && samples[taken[i]].offset < offset) {
			pick = i;
			offset = samples[taken[i]].offset;
		}
	}

	return pick;
}

/* lay_out — данные клипа в порядке исходника: куски дорожек и что копировать; кадры делят байты — false. */
bool lay_out(Plan &plan)
{
	std::vector<size_t> taken(plan.parts.size(), 0);
	size_t before = plan.parts.size();
	uint64_t raw_end = 0;

	for (size_t pick = next_part(plan, taken); pick < plan.parts.size(); pick = next_part(plan, taken)) {
		Part &part = plan.parts[pick];
		const Sample &sample = part.samples[taken[pick]];

		if (sample.offset < raw_end) {
			return false;
		}

		if (pick != before) {
			part.chunks.push_back({0, plan.bytes});
		}

		if (plan.ranges.empty() || sample.offset != raw_end) {
			plan.ranges.push_back({sample.offset, 0});
		}

		part.chunks.back().samples++;
		plan.ranges.back().size += sample.size;
		plan.bytes += sample.size;
		raw_end = sample.offset + sample.size;
		before = pick;
		taken[pick]++;
	}

	return true;
}

Plan refusal(const char *reason)
{
	Plan plan;

	plan.reason = reason;

	return plan;
}

} // namespace

Plan plan_of(const Movie &movie, const Window &window)
{
	const Track &video = movie.video;
	Span asked = clamp_window(window);

	if (asked.to <= asked.from || asked.from * video.scale >= video.end * 1000) {
		return refusal("empty");
	}

	size_t key = key_before(video, asked.from);

	if (key == video.samples.size()) {
		return refusal("format");
	}

	Shown shown = shown_until(video, key, asked.to);

	if (shown.span.to <= shown.span.from) {
		return refusal("empty");
	}

	Plan plan;
	long long times = (MOVIE_SCALE_MIN + video.scale - 1) / video.scale;
	Part picture = take(video, {key, shown.last}, shown.span.from);

	aim(picture, shown.span.from);
	picture.length = (shown.span.to - shown.span.from) * times;
	plan.scale = static_cast<uint32_t>(video.scale * times);
	plan.ms = rescale(shown.span.to - shown.span.from, video.scale, 1000);
	plan.parts.push_back(std::move(picture));

	if (movie.sound.has_value()) {
		Span heard = {rescale(shown.span.from, video.scale, movie.sound->scale),
			      rescale(shown.span.to, video.scale, movie.sound->scale)};
		std::optional<Part> sound = sound_part(*movie.sound, heard, plan.scale);

		if (sound.has_value() && sound->media > INT32_MAX) {
			return refusal("format");
		}

		if (sound.has_value()) {
			plan.parts.push_back(std::move(*sound));
		}
	}

	return lay_out(plan) ? plan : refusal("format");
}

} // namespace overlay::clip::mp4
