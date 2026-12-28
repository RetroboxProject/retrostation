#include "guis/GuiMobileConfig.h"

#include "views/MainTabs.h"
#include "components/TextComponent.h"
#include "guis/GuiMsgBox.h"
#include "renderers/Renderer.h"
#include "utils/Platform.h"
#include "utils/StringUtil.h"
#include "Log.h"
#include "LocaleES.h"
#include "Sound.h"
#include "ThemeData.h"
#include "Window.h"

#include <qrcodegen/qrcodegen.hpp>

#include <algorithm>
#include <cmath>

bool GuiMobileConfig::isAvailable()
{
	return MobileConfigServer::isAvailable();
}

void GuiMobileConfig::show(Window* window)
{
	const std::string address = Utils::Platform::queryIPAddress();
	if (address.empty())
	{
		window->pushGui(new GuiMsgBox(window, _("YOU ARE NOT CONNECTED TO A NETWORK"), _("OK"), nullptr, GuiMsgBoxIcon::ICON_ERROR));
		return;
	}

	std::unique_ptr<MobileConfigServer> server(new MobileConfigServer(window));
	const std::string wrong = server->start(address);
	if (!wrong.empty())
	{
		LOG(LogWarning) << "GuiMobileConfig: " << wrong;
		window->pushGui(new GuiMsgBox(window, _("THE PAGE COULD NOT START") + "\r\n" + wrong, _("OK"), nullptr, GuiMsgBoxIcon::ICON_ERROR));
		return;
	}

	window->pushGui(new GuiMobileConfig(window, std::move(server)));
}

GuiMobileConfig::GuiMobileConfig(Window* window, std::unique_ptr<MobileConfigServer> server)
	: PageView(window, _("CONFIGURE FROM YOUR PHONE")), mServer(std::move(server)), mCodeSize(0)
{
	mStatus = _("Waiting for your phone...");
	mServer->setOnApplied([this](int changed)
	{
		std::lock_guard<std::mutex> lock(mStatusMutex);
		mStatus = changed > 0 ? _("Applied") + " (" + std::to_string(changed) + ")" : _("There is nothing to apply.");
		mStatusDirty.store(true, std::memory_order_release);
	});

	buildCode();
	layoutTexts();
}

void GuiMobileConfig::layoutTexts()
{
	auto theme = ThemeData::getMenuTheme();
	const float W = mSize.x(), H = mSize.y();
	if (W <= 0.0f || H <= 0.0f)
		return;

	const unsigned int color = theme->Text.color;
	const std::string fontPath = theme->Text.font->getPath();
	auto textFont = Font::get((int)(H * 0.03f), fontPath);
	auto smallFont = Font::get((int)(H * 0.022f), fontPath);

	if (!mHintText)
		mHintText.reset(new TextComponent(mWindow, _("Scan the code with your phone, connected to the same network as this one."), textFont, faintText(0xC0), ALIGN_CENTER));
	else
	{
		mHintText->setFont(textFont);
		mHintText->setColor(faintText(0xC0));
	}
	mHintText->setPosition(W * 0.1f, H * 0.175f);
	mHintText->setSize(W * 0.8f, 0);

	std::string status;
	{
		std::lock_guard<std::mutex> lock(mStatusMutex);
		status = mStatus;
		mStatusDirty.store(false, std::memory_order_release);
	}
	if (!mStatusText)
		mStatusText.reset(new TextComponent(mWindow, status, textFont, color, ALIGN_CENTER));
	else
	{
		mStatusText->setValue(status);
		mStatusText->setFont(textFont);
		mStatusText->setColor(color);
	}
	mStatusText->setPosition(0, H * 0.80f);
	mStatusText->setSize(W, H * 0.05f);
	mStatusText->setVerticalAlignment(ALIGN_CENTER);

	if (!mAddressText)
		mAddressText.reset(new TextComponent(mWindow, mServer->url(), smallFont, faintText(0xB0), ALIGN_CENTER));
	else
	{
		mAddressText->setFont(smallFont);
		mAddressText->setColor(faintText(0xB0));
	}
	mAddressText->setPosition(W * 0.05f, H * 0.855f);
	mAddressText->setSize(W * 0.9f, 0);
}

void GuiMobileConfig::onSizeChanged()
{
	PageView::onSizeChanged();
	layoutTexts();
}

void GuiMobileConfig::buildCode()
{
	try
	{
		const qrcodegen::QrCode code = qrcodegen::QrCode::encodeText(mServer->url().c_str(), qrcodegen::QrCode::Ecc::LOW);
		mCodeSize = code.getSize();
		mModules.assign((size_t)mCodeSize * mCodeSize, false);
		for (int y = 0; y < mCodeSize; y++)
			for (int x = 0; x < mCodeSize; x++)
				mModules[(size_t)y * mCodeSize + x] = code.getModule(x, y);
	}
	catch (std::exception& e)
	{
		LOG(LogWarning) << "GuiMobileConfig: the code was not made: " << e.what();
		mCodeSize = 0;
	}
}

// (the server stops with this screen: the page does not load any more)
bool GuiMobileConfig::accept()
{
	Sound::navigation(Sound::Nav::Back);
	leave();
	return true;
}

bool GuiMobileConfig::input(InputConfig* config, Input input)
{
	if (input.value != 0 && config->isMappedTo(BUTTON_OK, input))
		return accept();

	// nothing else is for the screens below
	return PageView::input(config, input) || input.value != 0;
}

void GuiMobileConfig::renderPage(const Transform4x4f& trans)
{
	const float W = mSize.x(), H = mSize.y();
	if (!mHintText || !mStatusText || !mAddressText)
		layoutTexts();

	if (mStatusDirty.exchange(false, std::memory_order_acq_rel))
	{
		std::lock_guard<std::mutex> lock(mStatusMutex);
		mStatusText->setValue(mStatus);
	}

	mHintText->render(trans);

	// the code, black on white with its quiet border, so every phone reads it
	if (mCodeSize > 0)
	{
		const int border = 4;
		const float side = H * 0.5f;
		const float module = std::floor(side / (mCodeSize + 2 * border));
		const float size = module * (mCodeSize + 2 * border);
		const float x0 = (W - size) / 2, y0 = H * 0.27f;

		Renderer::setMatrix(trans);
		Renderer::drawRect(x0, y0, size, size, 0xFFFFFFFF);

		for (int y = 0; y < mCodeSize; y++)
		{
			// the dark modules of a row, in runs
			int x = 0;
			while (x < mCodeSize)
			{
				if (!mModules[(size_t)y * mCodeSize + x])
				{
					x++;
					continue;
				}

				int end = x;
				while (end < mCodeSize && mModules[(size_t)y * mCodeSize + end])
					end++;

				Renderer::drawRect(x0 + (border + x) * module, y0 + (border + y) * module, (end - x) * module, module, 0x000000FF);
				x = end;
			}
		}
	}

	mStatusText->render(trans);

	// the whole address, token included, to type or copy it in a computer: the one without the token is refused
	mAddressText->render(trans);
}

std::vector<HelpPrompt> GuiMobileConfig::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("CLOSE")));
	return prompts;
}
