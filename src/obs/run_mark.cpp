/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "run_mark.hpp"

#include <utility>

#include <QCoreApplication>
#include <QMetaObject>
#include <QSysInfo>

#include <obs-module.h>
#include <plugin-support.h>

#include "store.hpp"

namespace overlay {

namespace {

/* this_setup — версии плагина и OBS и ядро системы; ни имён, ни путей. */
run::Facts this_setup()
{
	run::Facts facts;
	QString os = QSysInfo::kernelType() + " " + QSysInfo::kernelVersion();

	facts.plugin = PLUGIN_VERSION;
	facts.obs = obs_get_version_string();
	facts.os = os.toStdString();

	return facts;
}

void tell_failed(SaveWord word)
{
	if (word == SaveWord::Failed) {
		obs_log(LOG_WARNING, "could not save the run mark");
	}
}

} // namespace

void RunMark::begin()
{
	FileDoor door = module_file_door("run.json");

	tell_failed(file.begin(std::move(door), this_setup()));
	obs_frontend_add_event_callback(on_frontend_event, this);

	if (file.is_unread()) {
		obs_log(LOG_WARNING, "the run mark is there but cannot be read: a normal start, its count stays");
	}

	if (safe()) {
		obs_log(LOG_WARNING,
			"safe start (version %s): OBS closed %d times in a row while loading, only the dock is on",
			PLUGIN_VERSION, file.mark().failed_starts);
	}
}

bool RunMark::safe() const
{
	return file.mark().safe;
}

void RunMark::reach(run::Stage stage)
{
	tell_failed(file.reach(stage));
}

void RunMark::try_again()
{
	tell_failed(file.try_again());
	obs_log(LOG_INFO, "safe start: the next start is a normal one");
}

void RunMark::end()
{
	obs_frontend_remove_event_callback(on_frontend_event, this);
	reach(run::Stage::Clean);
}

void RunMark::on_frontend_event(enum obs_frontend_event event, void *param)
{
	RunMark *run_mark = static_cast<RunMark *>(param);

	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		QMetaObject::invokeMethod(
			QCoreApplication::instance(),
			[run_mark] {
				if (run_mark->file.mark().stage == run::Stage::PostLoad) {
					run_mark->reach(run::Stage::Ready);
				}
			},
			Qt::QueuedConnection);
	}

	if (event == OBS_FRONTEND_EVENT_EXIT) {
		run_mark->reach(run::Stage::Exiting);
	}
}

} // namespace overlay
