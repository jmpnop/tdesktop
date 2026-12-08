// This file is part of Telegram Desktop MCP integration.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp/mcp_host_api.h"

#include "mcp/mcp_host_api_common.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_file_origin.h"
#include "data/data_media_types.h"
#include "data/data_photo.h"
#include "data/data_photo_media.h"
#include "history/history.h"
#include "history/history_item.h"
#include "ui/image/image.h"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QStandardPaths>
#include <QtCore/QUuid>

namespace MCP {
namespace {

using namespace Host;

constexpr auto kPollInterval = crl::time(250);
constexpr auto kThumbTimeout = crl::time(15000);

[[nodiscard]] QString FreePath(const QString &dir, QString name) {
	name.replace('/', '_').replace('\\', '_');
	if (name.isEmpty() || name.startsWith('.')) {
		name = u"file"_q + name;
	}
	const auto info = QFileInfo(name);
	const auto base = info.completeBaseName();
	const auto suffix = info.suffix().isEmpty()
		? QString()
		: ('.' + info.suffix());
	auto path = QDir(dir).filePath(name);
	for (auto i = 1; QFileInfo::exists(path); ++i) {
		path = QDir(dir).filePath(
			base + u" (%1)"_q.arg(i) + suffix);
	}
	return path;
}

[[nodiscard]] QString DocumentName(not_null<DocumentData*> document) {
	const auto name = document->filename();
	return name.isEmpty()
		? (u"document_%1"_q.arg(document->id))
		: name;
}

} // namespace

QJsonObject HostApi::filesDownload(const QJsonObject &params) {
	const auto item = ResolveItem(params);
	const auto media = item ? item->media() : nullptr;
	const auto dir = params["dest_dir"].toString();
	if (!item) {
		return InvalidParams(u"peer/msg_id: the client does not hold that message"_q);
	} else if (!media || (!media->document() && !media->photo())) {
		return InvalidParams(u"msg_id: the message has no file or photo"_q);
	} else if (dir.isEmpty() || !QFileInfo(dir).isDir()) {
		return InvalidParams(u"dest_dir: not an existing directory"_q);
	}
	auto download = std::make_unique<Download>();
	download->job = QUuid::createUuid().toString(QUuid::WithoutBraces);
	download->session = &item->history()->session();
	download->account = AccountName(download->session);
	if (const auto document = media->document()) {
		download->document = document;
		download->path = FreePath(dir, DocumentName(document));
		document->save(Data::FileOrigin(item->fullId()), download->path);
	} else {
		const auto photo = media->photo();
		download->photo = photo->createMediaView();
		download->path = FreePath(dir, u"photo_%1.jpg"_q.arg(photo->id));
		photo->load(Data::PhotoSize::Large, Data::FileOrigin(item->fullId()));
	}
	const auto result = QJsonObject{
		{ "job", download->job },
		{ "path", download->path },
	};
	_downloads.push_back(std::move(download));
	checkDownloads();
	if (!_downloads.empty() && !_downloadTimer.isActive()) {
		_downloadTimer.callEach(kPollInterval);
	}
	return Result(result);
}

void HostApi::checkDownloads() {
	for (auto i = _downloads.begin(); i != _downloads.end();) {
		const auto &d = **i;
		auto state = u"running"_q;
		auto received = int64();
		auto total = int64();
		if (ActiveSession() != d.session) {
			state = u"account_changed"_q;
		} else if (const auto document = d.document) {
			total = document->size;
			received = document->loadOffset();
			if (document->status == FileDownloadFailed) {
				state = u"failed"_q;
			} else if (document->cancelled()) {
				state = u"cancelled"_q;
			} else if (!document->loading()
				&& QFileInfo(d.path).size() == total
				&& total > 0) {
				state = u"done"_q;
				received = total;
			}
		} else if (d.photo->loaded()) {
			state = d.photo->saveToFile(d.path) ? u"done"_q : u"failed"_q;
			received = total = QFileInfo(d.path).size();
		}
		if (state != u"running"_q || received != d.reported) {
			push(QJsonObject{
				{ "kind", u"downloadProgress"_q },
				{ "account", d.account },
				{ "job", d.job },
				{ "path", d.path },
				{ "received", QString::number(received) },
				{ "total", QString::number(total) },
				{ "state", state },
			});
			(*i)->reported = received;
		}
		if (state == u"running"_q) {
			++i;
		} else {
			i = _downloads.erase(i);
		}
	}
	if (_downloads.empty()) {
		_downloadTimer.cancel();
	}
}

QJsonObject HostApi::filesPath(const QJsonObject &params) const {
	const auto item = ResolveItem(params);
	const auto media = item ? item->media() : nullptr;
	if (!item) {
		return InvalidParams(u"peer/msg_id: the client does not hold that message"_q);
	} else if (!media || (!media->document() && !media->photo())) {
		return InvalidParams(u"msg_id: the message has no file or photo"_q);
	}
	const auto document = media->document();
	const auto path = document ? document->filepath(true) : QString();
	return Result(QJsonObject{
		{ "path", path.isEmpty()
			? QJsonValue(QJsonValue::Null)
			: QJsonValue(path) },
	});
}

void HostApi::filesThumb(
		const QJsonObject &params,
		Fn<void(QJsonObject)> reply) {
	const auto item = ResolveItem(params);
	const auto media = item ? item->media() : nullptr;
	if (!item) {
		reply(InvalidParams(u"peer/msg_id: the client does not hold that message"_q));
		return;
	} else if (!media || (!media->document() && !media->photo())) {
		reply(InvalidParams(u"msg_id: the message has no file or photo"_q));
		return;
	}
	const auto large = (params["size"].toString() == u"large"_q);
	const auto origin = Data::FileOrigin(item->fullId());
	const auto dir = QDir(QStandardPaths::writableLocation(
		QStandardPaths::TempLocation)).filePath(u"tlgrm_host_thumbs"_q);
	QDir().mkpath(dir);
	auto image = Fn<Image*()>();
	if (const auto document = media->document()) {
		if (!document->hasThumbnail()) {
			reply(Error(u"no_thumbnail"_q, u"The file has no thumbnail"_q));
			return;
		}
		const auto view = document->createMediaView();
		view->thumbnailWanted(origin);
		image = [=] { return view->thumbnail(); };
	} else {
		const auto size = large
			? Data::PhotoSize::Large
			: Data::PhotoSize::Thumbnail;
		const auto view = media->photo()->createMediaView();
		view->wanted(size, origin);
		image = [=] { return view->image(size); };
	}
	const auto path = QDir(dir).filePath(
		u"%1_%2_%3.jpg"_q.arg(PeerString(item->history()->peer))
			.arg(item->id.bare)
			.arg(large ? u"large"_q : u"small"_q));
	const auto started = crl::now();
	const auto timer = std::make_shared<base::Timer>();
	const auto attempt = std::make_shared<Fn<void()>>();
	*attempt = [=] {
		if (const auto ready = image()) {
			timer->cancel();
			const auto saved = ready->original().save(path, "JPG");
			reply(saved
				? Result(QJsonObject{ { "path", path } })
				: Error(u"write_failed"_q, u"Could not write "_q + path));
			*attempt = nullptr;
		} else if (crl::now() - started > kThumbTimeout) {
			timer->cancel();
			reply(Error(
				u"timeout"_q,
				u"The thumbnail did not load within 15 s"_q));
			*attempt = nullptr;
		}
	};
	(*attempt)();
	if (*attempt) {
		timer->setCallback([=] {
			if (*attempt) {
				(*attempt)();
			}
		});
		timer->callEach(kPollInterval);
	}
}

} // namespace MCP
