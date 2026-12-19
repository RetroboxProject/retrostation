// HttpReq for Android: the network is HttpURLConnection, on the Kotlin side (HttpClient.kt).
//
// It does what HttpReq.cpp does with libcurl, as far as the callers can tell: the same statuses, the same
// messages for the errors, a download goes to "<file>.tmp" and is renamed when it is complete, and a request is
// asked about (status()) until it is not in progress anymore.

#include "HttpReq.h"

#include "Log.h"
#include "platform/android/AndroidBridge.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

#include <chrono>
#include <thread>

std::string HttpReq::urlEncode(const std::string &s)
{
	const std::string unreserved = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.~";

	std::string escaped;
	for (size_t i = 0; i < s.length(); i++)
	{
		if (unreserved.find_first_of(s[i]) != std::string::npos)
			escaped.push_back(s[i]);
		else
		{
			char buf[4];
			snprintf(buf, sizeof(buf), "%%%.2X", (unsigned char)s[i]);
			escaped.append(buf);
		}
	}
	return escaped;
}

void HttpReq::resetCookies()
{
	AndroidBridge::Http::resetCookies();
}

HttpReq::HttpReq(const std::string& url, const std::string& outputFilename)
	: mStatus(REQ_IN_PROGRESS), mId(-1), mFile(nullptr), mPercent(-1), mPosition(-1)
{
	HttpReqOptions options;
	options.outputFilename = outputFilename;
	performRequest(url, &options);
}

HttpReq::HttpReq(const std::string& url, HttpReqOptions* options)
	: mStatus(REQ_IN_PROGRESS), mId(-1), mFile(nullptr), mPercent(-1), mPosition(-1)
{
	performRequest(url, options);
}

void HttpReq::performRequest(const std::string& url, HttpReqOptions* options)
{
	mUrl = url;
	mQuietErrors = options != nullptr && options->quietErrors;

	if (options != nullptr && !options->outputFilename.empty())
		mFilePath = options->outputFilename;

	AndroidBridge::Http::Request request;
	request.url = url;
	request.userAgent = options != nullptr ? options->userAgent : HTTP_REQ_USERAGENT;

	if (options != nullptr)
	{
		request.postData = options->dataToPost;
		request.headers = options->customHeaders;
		request.connectTimeoutMs = (int)options->connectTimeout;
		request.verifySsl = options->verifySsl;
	}

	if (!mFilePath.empty())
	{
		mTempStreamPath = mFilePath + ".tmp";
		Utils::FileSystem::removeFile(mTempStreamPath);
		Utils::FileSystem::removeFile(mFilePath);

		request.outputPath = mTempStreamPath;
		mPosition = 0;
	}

	mId = AndroidBridge::Http::start(request);
	if (mId < 0)
	{
		mStatus = REQ_IO_ERROR;
		onError("the network is not available");
	}
}

void HttpReq::closeStream()
{
}

HttpReq::~HttpReq()
{
	if (mId >= 0)
		AndroidBridge::Http::release(mId);

	if (!mTempStreamPath.empty())
		Utils::FileSystem::removeFile(mTempStreamPath);
}

HttpReq::Status HttpReq::status()
{
	if (mStatus != REQ_IN_PROGRESS || mId < 0)
		return mStatus;

	AndroidBridge::Http::Progress progress;
	if (!AndroidBridge::Http::poll(mId, progress))
	{
		mStatus = REQ_IO_ERROR;
		onError("the request was lost");
		return mStatus;
	}

	if (progress.state == AndroidBridge::Http::RUNNING)
	{
		if (!mFilePath.empty())
		{
			mPosition = progress.position;
			mPercent = progress.total > 0 ? (int)(progress.position * 100LL / progress.total) : -1;
		}

		return mStatus;
	}

	if (progress.state != AndroidBridge::Http::DONE)
	{
		mStatus = REQ_IO_ERROR;
		onError(AndroidBridge::Http::error(mId).c_str());
		AndroidBridge::Http::release(mId);
		mId = -1;
		return mStatus;
	}

	// the answer: its headers and, when it is not a download, its body
	for (const auto& header : AndroidBridge::Http::headers(mId))
		mResponseHeaders[Utils::String::trim(header.first)] = Utils::String::trim(header.second);

	if (mFilePath.empty() || progress.status < 200 || progress.status > 299)
	{
		std::string body;
		if (AndroidBridge::Http::body(mId, body))
			mContent.write(body.data(), (std::streamsize)body.size());
	}

	AndroidBridge::Http::release(mId);
	mId = -1;

	const int code = progress.status;
	if (code < 200 || code > 299)
	{
		std::string err;

		if (code >= 400 && code <= 503)
		{
			if (mFilePath.empty())
			{
				const std::string content = mContent.str();
				if (!content.empty() && content.find("<body") != std::string::npos)
				{
					// the page of the error: its body is the message
					auto body = Utils::String::extractString(content, "<body", "</body>", true);
					body = Utils::String::replace(body, "\r", "");
					body = Utils::String::replace(body, "\n", "");
					body = Utils::String::replace(body, "</p>", "\r\n");
					body = Utils::String::replace(body, "<br>", "\r\n");
					body = Utils::String::replace(body, "<hr>", "\r\n");
					body = Utils::String::removeHtmlTags(body);

					if (!body.empty())
						err = "HTTP status " + std::to_string(code) + "\r\n" + body;
				}
				else
					err = content;
			}

			mStatus = code > 500 ? REQ_IO_ERROR : (Status)code;
		}
		else
			mStatus = REQ_IO_ERROR;

		if (err.empty())
			err = "HTTP status " + std::to_string(code);

		onError(err.c_str());
		return mStatus;
	}

	if (mFilePath.empty())
	{
		mStatus = REQ_SUCCESS;
		return mStatus;
	}

	bool renamed = Utils::FileSystem::renameFile(mTempStreamPath.c_str(), mFilePath.c_str());
	if (!renamed && Utils::FileSystem::copyFile(mTempStreamPath, mFilePath))
		renamed = true;

	if (renamed)
	{
		mStatus = REQ_SUCCESS;
		mPercent = 100;
	}
	else
	{
		mStatus = REQ_IO_ERROR;
		onError("file rename failed");
	}

	return mStatus;
}

std::string HttpReq::getContent()
{
	if (mFilePath.empty())
		return mContent.str();

	try
	{
		if (!Utils::FileSystem::exists(mTempStreamPath))
			return "";

		std::ifstream ifs(mTempStreamPath, std::ios_base::in | std::ios_base::binary);
		if (ifs.bad())
			return "";

		std::stringstream ofs;
		ofs << ifs.rdbuf();
		return ofs.str();
	}
	catch (...)
	{
		LOG(LogError) << "Error getting Http request content";
	}

	return "";
}

void HttpReq::onError(const char* msg)
{
	mErrorMsg = msg;
	if (mQuietErrors)
		LOG(LogDebug) << "HttpReq::onError (" << std::to_string(mStatus) << ") : " << mErrorMsg;
	else
		LOG(LogError) << "HttpReq::onError (" << std::to_string(mStatus) << ") : " << mErrorMsg;
}

std::string HttpReq::getErrorMsg()
{
	return mErrorMsg;
}

std::string HttpReq::getResponseHeader(const std::string& header)
{
	auto it = mResponseHeaders.find(header);
	return it != mResponseHeaders.cend() ? it->second : "";
}

bool HttpReq::wait()
{
	while (status() == HttpReq::REQ_IN_PROGRESS)
		std::this_thread::sleep_for(std::chrono::milliseconds(20));

	return status() == HttpReq::REQ_SUCCESS;
}
