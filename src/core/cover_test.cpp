/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cover.hpp"

#include <cmath>
#include <functional>

#include "testing.hpp"

/*
 * Сцены OBS → закрыт ли «Фон» картинкой игры. Таблица — от самой частой сцены стримера: «Фон» внизу, игра на весь
 * холст 1920×1080 над ним; каждый тест меняет в ней одно.
 */

namespace {

namespace cover = overlay::cover;

using cover::Affine;
using cover::Filter;
using cover::Holder;
using cover::Item;
using cover::Names;
using cover::Size;

const Size CANVAS = {1920, 1080};
const Names COVERED = {"Фон"};
const Names SEEN = {};

const char *const PICTURE_KINDS[] = {
	"game_capture",
	"monitor_capture",
	"dshow_input",
	"xshm_input_v2",
};

const int BITBLT = 1;
const int WGC = 2;
const int CUSTOM = 1;
const int ARGB = 100;
const int XRGB = 101;

/* at — элемент в точке `x`, `y` с масштабом `scale`. */
Affine at(double x, double y, double scale = 1)
{
	Affine place;

	place.xx = scale;
	place.yy = scale;
	place.dx = x;
	place.dy = y;

	return place;
}

/* turned — поворот вокруг центра холста и масштаб, как после «Rotate» и растяжки в OBS. */
Affine turned(double degrees, double scale)
{
	const double angle = degrees * std::acos(-1.0) / 180;
	const double cosine = std::cos(angle) * scale;
	const double sine = std::sin(angle) * scale;
	Affine place;

	place.xx = cosine;
	place.xy = sine;
	place.yx = -sine;
	place.yy = cosine;
	place.dx = 960 - (960 * cosine - 540 * sine);
	place.dy = 540 - (960 * sine + 540 * cosine);

	return place;
}

Item background()
{
	Item item;

	item.name = "Фон";
	item.kind = "browser_source";
	item.ours = true;
	item.size = CANVAS;

	return item;
}

Item game(const std::string &kind = "game_capture")
{
	Item item;

	item.name = "Игра";
	item.kind = kind;
	item.size = CANVAS;

	return item;
}

Item holder(Holder kind, std::vector<Item> children)
{
	Item item;

	item.name = "Набор";
	item.kind = kind == Holder::Group ? "group" : "scene";
	item.holder = kind;
	item.size = CANVAS;
	item.children = std::move(children);

	return item;
}

Filter filter(const std::string &id, double opacity = 0)
{
	Filter made;

	made.id = id;
	made.opacity = opacity;

	return made;
}

cover::Scene scene_of(std::vector<Item> items)
{
	cover::Scene scene;

	scene.canvas = CANVAS;
	scene.items = std::move(items);

	return scene;
}

/* covered — что закрыто в эфире с этими элементами снизу вверх. */
Names covered(std::vector<Item> items)
{
	cover::Stage stage;

	stage.air = scene_of(std::move(items));

	return cover::covered_inputs(stage);
}

/* under — «Фон» под игрой, в которой `change` поменял одно. */
Names under(const std::function<void(Item &item)> &change)
{
	Item above = game();

	change(above);

	return covered({background(), above});
}

/* inside — «Фон» под игрой в наборе `kind`, в котором `change` поменял одно. */
Names inside(Holder kind, const std::function<void(Item &item)> &change)
{
	Item set = holder(kind, {game()});

	change(set);

	return covered({background(), set});
}

} // namespace

OVERLAY_TEST(AGameOverTheWholeCanvasCoversTheBackground)
{
	CHECK(covered({background(), game()}) == COVERED);
}

OVERLAY_TEST(EveryKindOfAGamePictureCovers)
{
	for (const char *kind : PICTURE_KINDS) {
		CHECK(covered({background(), game(kind)}) == COVERED);
	}
}

OVERLAY_TEST(AnyOtherKindNeverCovers)
{
	for (const char *kind : {"browser_source", "image_source", "color_source", "ffmpeg_source", "xcomposite_input",
				 "some_new_capture", ""}) {
		CHECK(covered({background(), game(kind)}) == SEEN);
	}
}

OVERLAY_TEST(NothingAboveTheBackgroundLeavesItSeen)
{
	CHECK(covered({background()}) == SEEN);
}

OVERLAY_TEST(AGameUnderTheBackgroundDoesNotCoverIt)
{
	CHECK(covered({game(), background()}) == SEEN);
}

OVERLAY_TEST(AHiddenGameDoesNotCover)
{
	CHECK(under([](Item &item) { item.visible = false; }) == SEEN);
}

OVERLAY_TEST(AGameThatIsLostHasNoPictureAndDoesNotCover)
{
	CHECK(under([](Item &item) { item.size = {0, 0}; }) == SEEN);
	CHECK(under([](Item &item) { item.size = {1920, 0}; }) == SEEN);
}

OVERLAY_TEST(AHiddenBackgroundIsNotNamed)
{
	Item hidden = background();

	hidden.visible = false;

	CHECK(covered({hidden, game()}) == SEEN);
}

OVERLAY_TEST(OnlyOurBrowserInputsAreNamed)
{
	Item foreign = background();

	foreign.name = "Чужой виджет";
	foreign.ours = false;

	CHECK(covered({foreign, background(), game()}) == COVERED);
}

/* Прозрачность: VTuber-аватар поверх «Фона» — тоже захват игры на весь холст. */

OVERLAY_TEST(ATransparentGameCaptureDoesNotCover)
{
	CHECK(under([](Item &item) { item.traits.allow_transparency = true; }) == SEEN);
}

OVERLAY_TEST(AWindowCaptureCoversOnlyByBitBlt)
{
	Item window = game("window_capture");

	CHECK(covered({background(), window}) == SEEN);

	window.traits.method = WGC;
	CHECK(covered({background(), window}) == SEEN);

	window.traits.method = BITBLT;
	CHECK(covered({background(), window}) == COVERED);
}

OVERLAY_TEST(ACaptureDeviceWithAnAlphaFormatDoesNotCover)
{
	Item device = game("dshow_input");

	device.traits.res_type = CUSTOM;
	device.traits.video_format = ARGB;
	CHECK(covered({background(), device}) == SEEN);

	device.traits.video_format = XRGB;
	CHECK(covered({background(), device}) == COVERED);
}

OVERLAY_TEST(AFilterThatMayCutThePictureStopsTheCover)
{
	for (const char *id : {"chroma_key_filter", "chroma_key_filter_v2", "color_key_filter_v2", "luma_key_filter_v2",
			       "mask_filter", "mask_filter_v2", "crop_filter", "scroll_filter", "scale_filter",
			       "nv_greenscreen_filter", "shader_filter", "sharpness_filter_v9"}) {
		CHECK(under([id](Item &item) { item.filters = {filter(id)}; }) == SEEN);
	}
}

OVERLAY_TEST(AFilterThatKeepsThePictureOpaqueKeepsTheCover)
{
	for (const char *id : {"sharpness_filter", "sharpness_filter_v2", "clut_filter", "gpu_delay",
			       "async_delay_filter", "hdr_tonemap_filter"}) {
		CHECK(under([id](Item &item) { item.filters = {filter(id)}; }) == COVERED);
	}
}

OVERLAY_TEST(AColourFilterCoversOnlyAtFullOpacityInItsOwnUnits)
{
	CHECK(under([](Item &item) { item.filters = {filter("color_filter", 100)}; }) == COVERED);
	CHECK(under([](Item &item) { item.filters = {filter("color_filter", 50)}; }) == SEEN);
	CHECK(under([](Item &item) { item.filters = {filter("color_filter", 1)}; }) == SEEN);
	CHECK(under([](Item &item) { item.filters = {filter("color_filter_v2", 1)}; }) == COVERED);
	CHECK(under([](Item &item) { item.filters = {filter("color_filter_v2", 0.5)}; }) == SEEN);
}

OVERLAY_TEST(ASwitchedOffKeyAndASoundFilterDoNotStopTheCover)
{
	Filter off = filter("chroma_key_filter_v2");
	Filter sound = filter("vst_filter");

	off.enabled = false;
	sound.video = false;

	CHECK(under([&](Item &item) { item.filters = {off, sound}; }) == COVERED);
}

OVERLAY_TEST(OneCuttingFilterAmongKeepingOnesStopsTheCover)
{
	CHECK(under([](Item &item) { item.filters = {filter("clut_filter"), filter("chroma_key_filter_v2")}; }) ==
	      SEEN);
}

OVERLAY_TEST(ABlendModeOfTheGameStopsTheCover)
{
	CHECK(under([](Item &item) { item.plain_blend = false; }) == SEEN);
}

OVERLAY_TEST(AShowTransitionOfTheGameStopsTheCover)
{
	CHECK(under([](Item &item) { item.fading = true; }) == SEEN);
}

/* Место: четырёхугольник игры содержит «Фон», обрезанный по холсту, с точностью до пикселя. */

OVERLAY_TEST(AGameOnePixelShortCoversAndTwoPixelsShortDoesNot)
{
	CHECK(under([](Item &item) { item.size.width = 1919; }) == COVERED);
	CHECK(under([](Item &item) { item.size.width = 1917.9; }) == SEEN);
	CHECK(under([](Item &item) { item.place = at(1, 0); }) == COVERED);
	CHECK(under([](Item &item) { item.place = at(2.1, 0); }) == SEEN);
}

OVERLAY_TEST(ASmallGameWindowDoesNotCover)
{
	CHECK(under([](Item &item) { item.place = at(200, 100, 0.75); }) == SEEN);
}

OVERLAY_TEST(AGameStretchedToTheCanvasCovers)
{
	CHECK(under([](Item &item) {
		      item.size = {1280, 720};
		      item.place = at(0, 0, 1.5);
	      }) == COVERED);
}

OVERLAY_TEST(ACroppedGameCoversOnlyByWhatIsLeft)
{
	CHECK(under([](Item &item) { item.crop.right = 400; }) == SEEN);
	CHECK(under([](Item &item) {
		      item.size = {2320, 1080};
		      item.crop.right = 400;
	      }) == COVERED);
}

OVERLAY_TEST(AGameCutToItsBoundsDoesNotCover)
{
	CHECK(under([](Item &item) { item.bounds_crop = true; }) == SEEN);
}

OVERLAY_TEST(ATurnedGameCoversOnlyWhenItsCornersReachPastTheCanvas)
{
	CHECK(under([](Item &item) { item.place = turned(10, 1); }) == SEEN);
	CHECK(under([](Item &item) { item.place = turned(10, 1.5); }) == COVERED);
}

OVERLAY_TEST(AFlippedGameCovers)
{
	CHECK(under([](Item &item) {
		      item.place.xx = -1;
		      item.place.dx = 1920;
	      }) == COVERED);
}

OVERLAY_TEST(TheBackgroundOutsideTheCanvasNeedsNoCover)
{
	Item wide = background();

	wide.size = {2560, 1440};
	wide.place = at(-320, -180);

	CHECK(covered({wide, game()}) == COVERED);
}

OVERLAY_TEST(ASmallBackgroundUnderASmallGameIsCovered)
{
	Item small = background();
	Item window = game();

	small.place = at(500, 300, 0.25);
	window.place = at(400, 200, 0.5);

	CHECK(covered({small, window}) == COVERED);
}

OVERLAY_TEST(TwoGamesSideBySideDoNotCoverTogether)
{
	Item left = game();
	Item right = game();

	left.size.width = 960;
	right.size.width = 960;
	right.place = at(960, 0);

	CHECK(covered({background(), left, right}) == SEEN);
}

/* «Фон» в двух местах. */

OVERLAY_TEST(TheBackgroundSeenInOneOfItsTwoPlacesIsSeen)
{
	Item corner = background();

	corner.place = at(1500, 800, 0.2);

	CHECK(covered({background(), game(), corner}) == SEEN);

	Item left = background();
	Item right = background();
	Item window = game();

	left.size.width = 960;
	right.size.width = 960;
	right.place = at(960, 0);
	window.size.width = 960;
	window.place = at(960, 0);

	CHECK(covered({left, right, window}) == SEEN);
}

OVERLAY_TEST(TheBackgroundCoveredInBothItsPlacesIsNamedOnce)
{
	Item corner = background();

	corner.place = at(1500, 800, 0.2);

	CHECK(covered({background(), corner, game()}) == COVERED);
}

OVERLAY_TEST(AHiddenOrOffCanvasPlaceDoesNotKeepTheBackgroundSeen)
{
	Item hidden = background();
	Item away = background();

	hidden.visible = false;
	away.place = at(3000, 0);

	CHECK(covered({background(), game(), hidden, away}) == COVERED);
}

OVERLAY_TEST(TwoOfOurPagesAreNamedInTheirOwnRight)
{
	Item alerts = background();
	Item board = background();

	alerts.name = "Алерты";
	board.name = "Вторая плата";

	CHECK(covered({background(), board, game(), alerts}) == Names({"Вторая плата", "Фон"}));
}

/* Группы и вложенные сцены. */

OVERLAY_TEST(AGameInAPlainGroupOrNestedSceneCovers)
{
	for (Holder kind : {Holder::Group, Holder::Scene}) {
		CHECK(inside(kind, [](Item &) {}) == COVERED);
	}
}

OVERLAY_TEST(ASetWithItsOwnCropFilterBlendOrFadeDoesNotCover)
{
	for (Holder kind : {Holder::Group, Holder::Scene}) {
		CHECK(inside(kind, [](Item &set) { set.crop.left = 1; }) == SEEN);
		CHECK(inside(kind, [](Item &set) { set.bounds_crop = true; }) == SEEN);
		CHECK(inside(kind, [](Item &set) { set.filters = {filter("color_filter_v2", 0.5)}; }) == SEEN);
		CHECK(inside(kind, [](Item &set) { set.plain_blend = false; }) == SEEN);
		CHECK(inside(kind, [](Item &set) { set.fading = true; }) == SEEN);
		CHECK(inside(kind, [](Item &set) { set.visible = false; }) == SEEN);
	}
}

/*
 * Вложенную сцену OBS рисует в свою прозрачную текстуру: «Вычитание» обнуляет её прозрачность под непрозрачной
 * картинкой, «Затемнение» — под прозрачной, и сквозь дыру виден «Фон».
 */
OVERLAY_TEST(AnItemThatCutsAlphaInsideASetLeavesEverythingSeen)
{
	Item frame;

	frame.name = "Рамка";
	frame.kind = "image_source";
	frame.size = CANVAS;
	frame.plain_blend = false;
	frame.cuts_alpha = true;

	for (Holder kind : {Holder::Group, Holder::Scene}) {
		CHECK(covered({background(), holder(kind, {game(), frame})}) == SEEN);
	}

	CHECK(covered({background(), game(), frame}) == COVERED);

	frame.visible = false;

	CHECK(covered({background(), holder(Holder::Scene, {game(), frame})}) == COVERED);
}

OVERLAY_TEST(AnItemThatOnlyAddsLightInsideASetKeepsTheCover)
{
	Item glow;

	glow.name = "Свет";
	glow.kind = "image_source";
	glow.size = CANVAS;
	glow.plain_blend = false;

	for (Holder kind : {Holder::Group, Holder::Scene}) {
		CHECK(covered({background(), holder(kind, {game(), glow})}) == COVERED);
	}
}

OVERLAY_TEST(ASetScaledDownTakesItsGameWithIt)
{
	for (Holder kind : {Holder::Group, Holder::Scene}) {
		CHECK(inside(kind, [](Item &set) { set.place = at(0, 0, 0.5); }) == SEEN);
	}
}

OVERLAY_TEST(ANestedSceneCutsAGameThatIsLargerThanItself)
{
	Item large = game();

	large.place = at(-1920, -1080, 3);

	Item nested = holder(Holder::Scene, {large});
	Item group = holder(Holder::Group, {large});

	nested.place = at(480, 270, 0.5);
	group.place = at(480, 270, 0.5);

	CHECK(covered({background(), nested}) == SEEN);
	CHECK(covered({background(), group}) == COVERED);
}

OVERLAY_TEST(TheBackgroundInsideANestedSceneIsCoveredFromInsideAndFromAbove)
{
	Item both = holder(Holder::Scene, {background(), game()});
	Item alone = holder(Holder::Scene, {background()});

	CHECK(covered({both}) == COVERED);
	CHECK(covered({alone, game()}) == COVERED);
	CHECK(covered({game(), alone}) == SEEN);
}

OVERLAY_TEST(TheBackgroundInAHiddenSetIsNotNamed)
{
	Item set = holder(Holder::Group, {background()});

	set.visible = false;

	CHECK(covered({set, game()}) == SEEN);
}

OVERLAY_TEST(TheBackgroundInASetWhosePictureMovesItIsSeen)
{
	Item cropped = holder(Holder::Scene, {background()});
	Item scrolled = holder(Holder::Scene, {background()});

	cropped.bounds_crop = true;
	scrolled.filters = {filter("scroll_filter")};

	CHECK(covered({cropped, game()}) == SEEN);
	CHECK(covered({scrolled, game()}) == SEEN);
}

OVERLAY_TEST(ACroppedSetPutsTheBackgroundWhereTheCropLeavesIt)
{
	Item corner = background();
	Item window = game();

	corner.place = at(960, 540, 0.25);
	window.place = at(0, 0, 0.25);

	Item set = holder(Holder::Scene, {corner});

	set.crop.left = 960;
	set.crop.top = 540;

	CHECK(covered({set, window}) == COVERED);

	set.crop = {};

	CHECK(covered({set, window}) == SEEN);
}

OVERLAY_TEST(ASetTooDeepToReadLeavesEverythingSeen)
{
	Item deep = holder(Holder::Scene, {});

	deep.cut_off = true;

	CHECK(covered({background(), deep, game()}) == SEEN);

	deep.visible = false;

	CHECK(covered({background(), deep, game()}) == COVERED);
}

/* Переход и студийный режим. */

OVERLAY_TEST(NothingIsCoveredWhileASceneTransitionRuns)
{
	cover::Stage stage;

	stage.air = scene_of({background(), game()});
	CHECK(cover::covered_inputs(stage) == COVERED);

	stage.transition = true;
	CHECK(cover::covered_inputs(stage) == SEEN);
}

OVERLAY_TEST(InStudioModeTheBackgroundMustBeCoveredInThePreviewToo)
{
	cover::Stage stage;

	stage.air = scene_of({background(), game()});
	stage.others = {scene_of({background()})};
	CHECK(cover::covered_inputs(stage) == SEEN);

	stage.others = {scene_of({background(), game()})};
	CHECK(cover::covered_inputs(stage) == COVERED);

	stage.others = {scene_of({game()})};
	CHECK(cover::covered_inputs(stage) == COVERED);
}

OVERLAY_TEST(TheBackgroundOnlyInThePreviewIsNotNamed)
{
	cover::Stage stage;

	stage.air = scene_of({game()});
	stage.others = {scene_of({background(), game()})};

	CHECK(cover::covered_inputs(stage) == SEEN);
}

/* Другие холсты OBS: вертикаль или холст чужого плагина с тем же «Фоном». */

OVERLAY_TEST(TheBackgroundSeenOnAnotherCanvasIsNotNamed)
{
	cover::Scene vertical = scene_of({background()});
	cover::Stage stage;

	vertical.canvas = {1080, 1920};
	stage.air = scene_of({background(), game()});
	stage.others = {scene_of({background(), game()}), vertical};

	CHECK(cover::covered_inputs(stage) == SEEN);
}

OVERLAY_TEST(TheBackgroundCoveredOnEveryCanvasIsNamed)
{
	Item tall = game();
	cover::Scene vertical;
	cover::Stage stage;

	tall.size = {1080, 1920};
	vertical.canvas = {1080, 1920};
	vertical.items = {background(), tall};
	stage.air = scene_of({background(), game()});
	stage.others = {vertical};

	CHECK(cover::covered_inputs(stage) == COVERED);
}

OVERLAY_TEST(ACanvasWithoutTheBackgroundDoesNotKeepItSeen)
{
	cover::Stage stage;

	stage.air = scene_of({background(), game()});
	stage.others = {scene_of({}), scene_of({game("dshow_input")})};

	CHECK(cover::covered_inputs(stage) == COVERED);
}

OVERLAY_TEST(ACanvasTooDeepToReadLeavesEverythingSeen)
{
	Item deep = holder(Holder::Scene, {});
	cover::Stage stage;

	deep.cut_off = true;
	stage.air = scene_of({background(), game()});
	stage.others = {scene_of({deep})};

	CHECK(cover::covered_inputs(stage) == SEEN);
}
