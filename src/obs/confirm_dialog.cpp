/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "confirm_dialog.hpp"

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <obs-frontend-api.h>
#include <obs-module.h>

namespace overlay {

namespace {

const QString DOTS =
	QString::fromUtf8("\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2"); // четыре точки перед подсказкой ключа

QString word(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QLabel *line_of(QWidget *parent, const QString &text)
{
	QLabel *label = new QLabel(text, parent);

	label->setWordWrap(true);
	label->setTextFormat(Qt::PlainText);

	return label;
}

} // namespace

void ask_confirm(const ConfirmView &view, std::function<void(bool allowed)> done)
{
	QWidget *main_window = static_cast<QWidget *>(obs_frontend_get_main_window());
	QDialog *dialog = new QDialog(main_window);
	QVBoxLayout *layout = new QVBoxLayout(dialog);
	QDialogButtonBox *buttons = new QDialogButtonBox(dialog);
	QString name = QString::fromStdString(view.name);

	dialog->setWindowTitle(word("Multistream.ConfirmTitle"));
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setModal(true);

	layout->addWidget(line_of(dialog, word("Multistream.ConfirmText").arg(name)));
	layout->addWidget(line_of(dialog, word("Multistream.ConfirmHost").arg(QString::fromStdString(view.host))));
	layout->addWidget(
		line_of(dialog, word("Multistream.ConfirmKey").arg(DOTS + QString::fromStdString(view.hint))));
	layout->addWidget(
		line_of(dialog, word(view.vertical ? "Multistream.ConfirmVertical" : "Multistream.ConfirmMain")));
	layout->addWidget(line_of(dialog, word("Multistream.ConfirmNote")));

	QPushButton *allow = buttons->addButton(word("Multistream.Allow"), QDialogButtonBox::AcceptRole);
	QPushButton *deny = buttons->addButton(word("Multistream.Deny"), QDialogButtonBox::RejectRole);

	deny->setDefault(true);
	allow->setAutoDefault(false);
	layout->addWidget(buttons);

	QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
	QObject::connect(dialog, &QDialog::finished, dialog, [done](int result) { done(result == QDialog::Accepted); });

	dialog->open();
}

} // namespace overlay
