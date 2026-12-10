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
#include "data/data_session.h"
#include "history/history.h"
#include "history/history_item.h"
#include "main/main_session.h"
#include "ui/image/image.h"
#include "apiwrap.h"
#include "base/random.h"
#include "base/weak_ptr.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QStandardPaths>
#include <QtCore/QUuid>

namespace MCP {
namespace {

using namespace Host;

constexpr auto kPollInterval = crl::time(250);
constexpr auto kUseBigFilesFrom = int64(10 * 1024 * 1024);
constexpr auto kMaxUploadParts = 4000;
constexpr auto kUploadWindow = 4;
constexpr auto kDefaultUploadTimeout = 10 * 60 * 1000;
constexpr auto kMaxUploadTimeout = 60 * 60 * 1000;

struct Upload {
	base::weak_ptr<Main::Session> session;
	QFile file;
	QString name;
	int64 size = 0;
	int partSize = 0;
	int parts = 0;
	uint64 id = 0;
	int next = 0;
	int inFlight = 0;
	int saved = 0;
	bool finished = false;
	QCryptographicHash md5 = QCryptographicHash(QCryptographicHash::Md5);
	Fn<void(QJsonObject)> reply;
};

[[nodiscard]] int UploadPartSize(int64 size) {
	if (size < 1024 * 1024) {
		return 32 * 1024;
	} else if (size <= 32 * 1024 * 1024) {
		return 64 * 1024;
	}
	for (const auto part : { 128 * 1024, 256 * 1024, 512 * 1024 }) {
		if ((size + part - 1) / part <= kMaxUploadParts) {
			return part;
		}
	}
	return 0;
}

void FinishUpload(const std::shared_ptr<Upload> &upload, QJsonObject result) {
	if (!upload->finished) {
		upload->finished = true;
		upload->file.close();
		base::take(upload->reply)(std::move(result));
	}
}

void PumpUpload(const std::shared_ptr<Upload> &upload) {
	const auto session = upload->session.get();
	if (upload->finished) {
		return;
	} else if (!session) {
		FinishUpload(upload, Error(
			u"account_changed"_q,
			u"The account signed out during the upload"_q));
		return;
	} else if (upload->saved == upload->parts) {
		const auto big = (upload->size > kUseBigFilesFrom);
		const auto md5 = QString::fromLatin1(upload->md5.result().toHex());
		const auto file = big
			? MTPInputFile(MTP_inputFileBig(
				MTP_long(upload->id),
				MTP_int(upload->parts),
				MTP_string(upload->name)))
			: MTPInputFile(MTP_inputFile(
				MTP_long(upload->id),
				MTP_int(upload->parts),
				MTP_string(upload->name),
				MTP_string(md5)));
		auto decoded = TlDecoded(file, u"InputFile"_q);
		FinishUpload(upload, decoded.error.isEmpty()
			? Result(QJsonObject{
				{ "input_file", std::move(decoded.value) },
				{ "size", QString::number(upload->size) },
				{ "md5", md5 },
			})
			: Error(
				u"undecodable_result"_q,
				u"The uploaded file did not encode as InputFile: "_q
					+ decoded.error));
		return;
	}
	while (upload->inFlight < kUploadWindow && upload->next < upload->parts) {
		const auto part = upload->next++;
		const auto expected = int(std::min(
			int64(upload->partSize),
			upload->size - int64(part) * upload->partSize));
		const auto bytes = upload->file.read(expected);
		if (bytes.size() != expected) {
			FinishUpload(upload, Error(
				u"read_failed"_q,
				u"The file changed or could not be read"_q));
			return;
		}
		upload->md5.addData(bytes);
		++upload->inFlight;
		const auto done = [=](const MTPBool &result) {
			--upload->inFlight;
			if (!mtpIsTrue(result)) {
				FinishUpload(upload, Error(
					u"upload_failed"_q,
					u"Telegram refused a file part"_q));
				return;
			}
			++upload->saved;
			PumpUpload(upload);
		};
		const auto fail = [=](const MTP::Error &error) {
			--upload->inFlight;
			FinishUpload(upload, Error(
				error.type(),
				u"Telegram answered %1 %2"_q
					.arg(error.code())
					.arg(error.type()),
				QJsonObject{
					{ "rpc_code", error.code() },
					{ "rpc_type", error.type() },
				}));
		};
		if (upload->size > kUseBigFilesFrom) {
			session->api().request(MTPupload_SaveBigFilePart(
				MTP_long(upload->id),
				MTP_int(part),
				MTP_int(upload->parts),
				MTP_bytes(bytes)
			)).done(done).fail(fail).send();
		} else {
			session->api().request(MTPupload_SaveFilePart(
				MTP_long(upload->id),
				MTP_int(part),
				MTP_bytes(bytes)
			)).done(done).fail(fail).send();
		}
	}
}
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

void HostApi::withItem(
		const QJsonObject &params,
		Fn<void(QJsonObject)> reply,
		Fn<void(not_null<HistoryItem*>)> done) {
	const auto session = ActiveSession();
	const auto peer = session
		? ResolvePeer(session, params["peer"])
		: nullptr;
	const auto msgId = MsgId(params["msg_id"].toInteger());
	if (!session) {
		reply(Error(u"not_logged_in"_q, u"Tlgrm is not logged in"_q));
		return;
	} else if (!peer) {
		reply(InvalidParams(u"peer: the client does not know that peer"_q));
		return;
	} else if (!IsServerMsgId(msgId)) {
		reply(InvalidParams(u"msg_id: a server message id"_q));
		return;
	} else if (const auto item = session->data().message(peer->id, msgId)) {
		done(item);
		return;
	}
	const auto peerId = peer->id;
	session->api().requestMessageData(peer, msgId, [=] {
		if (ActiveSession() != session) {
			reply(Error(
				u"account_changed"_q,
				u"The account changed while the message was loading"_q));
		} else if (const auto item = session->data().message(peerId, msgId)) {
			done(item);
		} else {
			reply(InvalidParams(u"msg_id: no such message on the server"_q));
		}
	});
}

QJsonObject HostApi::filesDownload(
		not_null<HistoryItem*> item,
		const QJsonObject &params,
		const void *client) {
	const auto media = item->media();
	const auto dir = params["dest_dir"].toString();
	if (!media || (!media->document() && !media->photo())) {
		return InvalidParams(u"msg_id: the message has no file or photo"_q);
	} else if (dir.isEmpty() || !QFileInfo(dir).isDir()) {
		return InvalidParams(u"dest_dir: not an existing directory"_q);
	}
	auto download = std::make_unique<Download>();
	download->job = QUuid::createUuid().toString(QUuid::WithoutBraces);
	download->client = client;
	download->session = &item->history()->session();
	download->account = AccountName(download->session);
	download->accountId = AccountId(download->session);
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

void HostApi::filesUpload(
		const QJsonObject &params,
		Fn<void(QJsonObject)> reply) {
	const auto session = ActiveSession();
	if (!session) {
		reply(Error(u"not_logged_in"_q, u"Tlgrm is not logged in"_q));
		return;
	}
	const auto timeout = params["timeout_ms"].toInt(kDefaultUploadTimeout);
	if (timeout <= 0 || timeout > kMaxUploadTimeout) {
		reply(InvalidParams(u"timeout_ms: 1 to 3600000"_q));
		return;
	}
	const auto path = params["path"].toString();
	const auto info = QFileInfo(path);
	const auto upload = std::make_shared<Upload>();
	upload->size = info.size();
	upload->partSize = UploadPartSize(upload->size);
	if (path.isEmpty() || !info.isFile()) {
		reply(InvalidParams(u"path: not an existing file"_q));
		return;
	} else if (upload->size <= 0 || !upload->partSize) {
		reply(InvalidParams(u"path: the file is empty or over 2000 MB"_q));
		return;
	}
	upload->file.setFileName(path);
	if (!upload->file.open(QIODevice::ReadOnly)) {
		reply(InvalidParams(u"path: the file cannot be read"_q));
		return;
	}
	upload->session = base::make_weak(session);
	upload->name = info.fileName();
	upload->parts = int((upload->size + upload->partSize - 1)
		/ upload->partSize);
	upload->id = base::RandomValue<uint64>();
	upload->reply = std::move(reply);
	QTimer::singleShot(timeout, qApp, [weak = std::weak_ptr(upload)] {
		if (const auto upload = weak.lock()) {
			FinishUpload(upload, Error(
				u"timeout"_q,
				u"The upload did not finish in time"_q));
		}
	});
	PumpUpload(upload);
}

QJsonObject HostApi::filesCancel(
		const QJsonObject &params,
		const void *client) {
	const auto job = params["job"].toString();
	const auto i = ranges::find_if(_downloads, [&](const auto &download) {
		return (download->job == job) && (download->client == client);
	});
	if (i == _downloads.end()) {
		return InvalidParams(u"job: no such running download"_q);
	}
	const auto download = std::move(*i);
	_downloads.erase(i);
	if (download->document) {
		download->document->cancel();
	} else {
		download->photo->owner()->cancel();
	}
	QFile::remove(download->path);
	push(QJsonObject{
		{ "kind", u"downloadProgress"_q },
		{ "account", download->account },
		{ "account_id", download->accountId },
		{ "job", download->job },
		{ "path", download->path },
		{ "received", QString::number(std::max(download->reported, int64())) },
		{ "total", QString::number(download->document
			? download->document->size
			: int64()) },
		{ "state", u"cancelled"_q },
	});
	if (_downloads.empty()) {
		_downloadTimer.cancel();
	}
	return Result(QJsonObject{ { "cancelled", true } });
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
			if (state == u"done"_q) {
				_savedPhotos[{ d.account, d.photo->owner()->id }] = d.path;
			}
		}
		if (state != u"running"_q || received != d.reported) {
			push(QJsonObject{
				{ "kind", u"downloadProgress"_q },
				{ "account", d.account },
				{ "account_id", d.accountId },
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

QJsonObject HostApi::filesPath(not_null<HistoryItem*> item) const {
	const auto media = item->media();
	if (!media || (!media->document() && !media->photo())) {
		return InvalidParams(u"msg_id: the message has no file or photo"_q);
	}
	const auto document = media->document();
	const auto path = [&] {
		if (document) {
			return document->filepath(true);
		}
		const auto i = _savedPhotos.find({
			AccountName(&item->history()->session()),
			media->photo()->id,
		});
		return (i != end(_savedPhotos) && QFileInfo::exists(i->second))
			? i->second
			: QString();
	}();
	return Result(QJsonObject{
		{ "path", path.isEmpty()
			? QJsonValue(QJsonValue::Null)
			: QJsonValue(path) },
	});
}

void HostApi::filesThumb(
		not_null<HistoryItem*> item,
		const QJsonObject &params,
		Fn<void(QJsonObject)> reply) {
	const auto media = item->media();
	if (!media || (!media->document() && !media->photo())) {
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
