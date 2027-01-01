/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "target_form.hpp"

#include <algorithm>
#include <memory>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>

#include <obs-module.h>

namespace overlay {

QString word(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QLabel *note_of(QWidget *parent, const QString &text)
{
	QLabel *label = new QLabel(text, parent);

	label->setWordWrap(true);
	label->setTextFormat(Qt::PlainText);

	return label;
}

namespace {

/* FormFields — поля окна правки цели. */
struct FormFields {
	QComboBox *server;
	QComboBox *platform;
	QLineEdit *name;
	QLineEdit *url;
	QLabel *url_note;
	QLineEdit *key;
	QComboBox *canvas;
	QCheckBox *enabled;
	QCheckBox *picture;
	QLabel *picture_note;
	PictureLine line; // своя картинка YouTube: видна ли и можно ли её включить
};

/* canvas_of — холст, выбранный в окне правки. */
stream::Canvas canvas_of(const FormFields &fields)
{
	return fields.canvas->currentIndex() == 1 ? stream::Canvas::Vertical : stream::Canvas::Main;
}

/*
 * picture_of — своя картинка из окна: галочка, пока её видно; спрятанная флагом — прежний выбор цели.
 *
 * Заметки:
 * - Закрытый флаг не стирает выбор стримера: откроется — картинка вернётся сама.
 */
bool picture_of(const FormFields &fields, const local::TargetForm &form, const local::StoredTarget *current)
{
	if (!fields.line.shown) {
		return current != nullptr && current->own_picture;
	}

	return fields.picture->isChecked() && fields.line.hardware && local::fits_picture(form.platform, form.canvas);
}

/* platform_label — площадка в списке окна правки. */
QString platform_label(stream::Platform platform)
{
	switch (platform) {
	case stream::Platform::YouTube:
		return word("Targets.YouTube");
	case stream::Platform::Twitch:
		return word("Targets.Twitch");
	case stream::Platform::Custom:
		break;
	}

	return word("Targets.Custom");
}

/*
 * follow_platform — строки окна по площадке: адрес с подсказкой — только у своей, сервер — только у Twitch, у Twitch —
 * только 16:9, своя картинка — только у YouTube 16:9 при флаге `youtube-canvas`.
 *
 * Заметки:
 * - Прячется строка целиком (`setRowVisible`): у спрятанного поля оставалась бы его подпись.
 * - Без кодирования на видеокарте галочка своей картинки не включается, а строка под ней говорит почему.
 */
void follow_platform(QFormLayout *layout, const FormFields &fields)
{
	auto platform = static_cast<stream::Platform>(fields.platform->currentData().toInt());
	bool twitch = platform == stream::Platform::Twitch;
	bool custom = platform == stream::Platform::Custom;

	layout->setRowVisible(fields.url, custom);
	layout->setRowVisible(fields.url_note, custom);
	layout->setRowVisible(fields.server, twitch);

	if (twitch) {
		fields.canvas->setCurrentIndex(0);
	}

	fields.canvas->setEnabled(!twitch);

	bool picture = fields.line.shown && local::fits_picture(platform, canvas_of(fields));

	layout->setRowVisible(fields.picture, picture);
	layout->setRowVisible(fields.picture_note, picture);
	fields.picture->setEnabled(fields.line.hardware);
	fields.picture_note->setText(word(fields.line.hardware ? "Targets.PictureCost" : "Targets.PictureSoftware"));

	if (!fields.line.hardware) {
		fields.picture->setChecked(false);
	}
}

FormFields fields_of(QDialog *dialog, const FormContext &context)
{
	const local::StoredTarget *current = context.current;
	std::vector<stream::Platform> platforms = local::offered_platforms(context.main);
	bool listed = current == nullptr ||
		      std::find(platforms.begin(), platforms.end(), current->platform) != platforms.end();
	FormFields fields = {new QComboBox(dialog),
			     new QComboBox(dialog),
			     new QLineEdit(dialog),
			     new QLineEdit(dialog),
			     note_of(dialog, word("Targets.UrlNote")),
			     new QLineEdit(dialog),
			     new QComboBox(dialog),
			     new QCheckBox(word("Targets.Enabled"), dialog),
			     new QCheckBox(word("Targets.Picture"), dialog),
			     note_of(dialog, word("Targets.PictureCost")),
			     context.picture};

	if (!listed) {
		platforms.insert(platforms.begin(), current->platform);
	}

	for (const stream::ServerItem &server : context.servers) {
		QString name = server.name.empty() ? word("Targets.ServerAuto") : QString::fromStdString(server.name);

		fields.server->addItem(name, QString::fromStdString(server.value));
	}

	for (stream::Platform platform : platforms) {
		fields.platform->addItem(platform_label(platform), static_cast<int>(platform));
	}

	fields.canvas->addItem(word("Targets.Main"));
	fields.canvas->addItem(word("Targets.Vertical"));
	fields.key->setEchoMode(QLineEdit::Password);
	fields.name->setPlaceholderText(word("Targets.NameHint"));
	fields.url->setPlaceholderText(word("Targets.UrlHint"));
	fields.enabled->setChecked(current == nullptr || current->enabled);
	fields.picture->setChecked(current != nullptr && local::wants_picture(*current));

	if (current != nullptr) {
		fields.platform->setCurrentIndex(fields.platform->findData(static_cast<int>(current->platform)));
		fields.name->setText(QString::fromStdString(current->name));
		fields.url->setText(current->platform == stream::Platform::Custom ? QString::fromStdString(current->url)
										  : QString());
		fields.server->setCurrentIndex(
			std::max(0, fields.server->findData(QString::fromStdString(current->url))));
		fields.canvas->setCurrentIndex(current->canvas == stream::Canvas::Vertical ? 1 : 0);
		fields.key->setPlaceholderText(
			word("Targets.KeyKeep").arg(QString::fromUtf8(DOTS) + QString::fromStdString(current->hint)));
	}

	return fields;
}

const int FORM_WIDTH_CHARS = 68; // ширина окна правки в средних знаках шрифта: адрес сервера виден целиком

} // namespace

bool ask_form(QWidget *parent, const FormContext &context, local::TargetForm &form)
{
	const local::StoredTarget *current = context.current;
	QPointer<QDialog> dialog = new QDialog(parent);
	QFormLayout *layout = new QFormLayout(dialog);
	FormFields fields = fields_of(dialog, context);
	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, dialog);

	dialog->setWindowTitle(current == nullptr ? word("Targets.Add") : word("Targets.Edit"));
	dialog->setMinimumWidth(dialog->fontMetrics().averageCharWidth() * FORM_WIDTH_CHARS);
	layout->addRow(word("Targets.Platform"), fields.platform);
	layout->addRow(word("Targets.Name"), fields.name);
	layout->addRow(word("Targets.Url"), fields.url);
	layout->addRow(QString(), fields.url_note);
	layout->addRow(word("Targets.Server"), fields.server);
	layout->addRow(word("Targets.Key"), fields.key);
	layout->addRow(word("Targets.Canvas"), fields.canvas);
	layout->addRow(fields.enabled);
	layout->addRow(fields.picture);
	layout->addRow(QString(), fields.picture_note);
	layout->addRow(buttons);
	follow_platform(layout, fields);

	for (QComboBox *box : {fields.platform, fields.canvas}) {
		QObject::connect(box, &QComboBox::currentIndexChanged, dialog, [layout, fields, dialog](int) {
			follow_platform(layout, fields);
			dialog->adjustSize();
		});
	}
	QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);

	int result = dialog->exec();
	std::unique_ptr<QDialog> alive(dialog); // пусто — форму удалила OBS

	if (alive == nullptr || result != QDialog::Accepted) {
		return false;
	}

	form.platform = static_cast<stream::Platform>(fields.platform->currentData().toInt());
	form.name = fields.name->text().trimmed().toStdString();
	bool twitch = form.platform == stream::Platform::Twitch;

	form.url = twitch ? fields.server->currentData().toString().toStdString()
			  : fields.url->text().trimmed().toStdString();
	QString key = fields.key->text().trimmed();

	form.key = key.toStdString();
	key.fill(QChar(u'\0'));
	key.clear();
	form.canvas = canvas_of(fields);
	form.enabled = fields.enabled->isChecked();
	form.own_picture = picture_of(fields, form, current);
	fields.key->clear();

	return true;
}

} // namespace overlay
