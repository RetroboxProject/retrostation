// Stand-in for HttpReq.cpp, built with -DNO_CURL=ON.
//
// Every request ends at once with an I/O error, so callers take their usual
// "offline" path. A platform backend (HttpURLConnection on Android) will
// replace this file.

#include "HttpReq.h"

#include "Log.h"

namespace
{
	const char* const NO_BACKEND = "HTTP is not available in this build";
}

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
}

HttpReq::HttpReq(const std::string& url, const std::string& outputFilename)
	: mStatus(REQ_IN_PROGRESS), mFile(nullptr), mPercent(0), mPosition(0)
{
	HttpReqOptions options;
	options.outputFilename = outputFilename;
	performRequest(url, &options);
}

HttpReq::HttpReq(const std::string& url, HttpReqOptions* options)
	: mStatus(REQ_IN_PROGRESS), mFile(nullptr), mPercent(0), mPosition(0)
{
	performRequest(url, options);
}

HttpReq::~HttpReq()
{
	closeStream();
}

void HttpReq::performRequest(const std::string& url, HttpReqOptions* options)
{
	mUrl = url;
	mQuietErrors = options != nullptr && options->quietErrors;
	mStatus = REQ_IO_ERROR;
	onError(NO_BACKEND);
}

void HttpReq::closeStream()
{
}

HttpReq::Status HttpReq::status()
{
	return mStatus;
}

std::string HttpReq::getContent()
{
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
	return status() == HttpReq::REQ_SUCCESS;
}
