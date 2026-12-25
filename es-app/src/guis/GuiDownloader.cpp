#include "guis/GuiDownloader.h"

#include "LocaleES.h"
#include "ThemeData.h"
#include "Window.h"
#include "components/TextComponent.h"
#include "components/WebImageComponent.h"
#include "utils/StringUtil.h"

#include <algorithm>
#include <cmath>

namespace
{
	// A row of the list: the state, the name over the details, and the picture at the end
	class DownloadRow : public ComponentGrid
	{
	public:
		DownloadRow(Window* window, const std::string& glyph, const std::string& name, const std::string& details, const std::string& picture, bool pictures, bool faint)
			: ComponentGrid(window, Vector2i(4, 4))
		{
			const auto theme = ThemeData::getMenuTheme();
			const float letter = theme->Text.font->getLetterHeight();

			mGlyph = std::make_shared<TextComponent>(window, glyph, theme->Text.font, theme->Text.color, ALIGN_LEFT);
			mName = std::make_shared<TextComponent>(window, name, theme->Text.font, theme->Text.color);
			mDetails = std::make_shared<TextComponent>(window, details, theme->TextSmall.font, theme->Text.color);
			mName->setVerticalAlignment(ALIGN_CENTER);
			mGlyph->setVerticalAlignment(ALIGN_CENTER);
			mDetails->setVerticalAlignment(ALIGN_TOP);
			mGlyph->setOpacity(faint ? 120 : 255);
			mName->setOpacity(faint ? 150 : 255);
			mDetails->setOpacity(faint ? 120 : 192);

			setEntry(mGlyph, Vector2i(0, 1), false, true);
			setEntry(mName, Vector2i(1, 1), false, true);
			setEntry(mDetails, Vector2i(1, 2), false, true);

			const float nameH = theme->Text.font->getHeight();
			const float detailsH = mDetails->getSize().y();
			const float height = std::round((nameH + detailsH) * 1.15f);
			const float pictureW = pictures ? std::round(height * 16.0f / 9.0f) : 0.0f;

			setColWidth(0, std::round(letter * 2.6f), false);
			setColWidth(2, pictures ? letter : 0.0f, false);
			setColWidth(3, pictureW, false);
			setRowHeight(1, nameH, false);
			setRowHeight(2, detailsH, false);

			if (!picture.empty())
			{
				const Vector2f most(pictureW, height * 0.88f);
				mPicture = std::make_shared<WebImageComponent>(window, 600); // (kept for 10 minutes)
				mPicture->setImage(picture, false, most);
				mPicture->setMaxSize(most);
				mPicture->setRoundCorners(0.03f);
				setEntry(mPicture, Vector2i(3, 0), false, false, Vector2i(1, 4));
			}

			setSize(Vector2f(0, height));
		}

		void setColor(unsigned int color) override
		{
			for (auto& text : { mGlyph, mName, mDetails })
				text->setColor(color);
		}

		void update(int deltaTime) override
		{
			ComponentGrid::update(deltaTime);
			if (mPicture != nullptr)
				mPicture->update(deltaTime);
		}

	private:
		std::shared_ptr<TextComponent> mGlyph, mName, mDetails;
		std::shared_ptr<ImageComponent> mPicture;
	};
}

GuiDownloader::GuiDownloader(Window* window, const std::string& title, bool tabbedUI, ContentInstaller::ContentType install, ContentInstaller::ContentType uninstall)
	: GuiSettings(window, title, "-----", nullptr, false, tabbedUI), mInstall(install), mUninstall(uninstall)
{
	mMenu.setUpdateType(ComponentListFlags::UpdateType::UPDATE_ALWAYS);

	ContentInstaller::RegisterNotify(this);
}

GuiDownloader::~GuiDownloader()
{
	ContentInstaller::UnregisterNotify(this);
}

void GuiDownloader::OnContentInstalled(int contentType, std::string /*contentName*/, bool /*success*/)
{
	if (contentType == mInstall || contentType == mUninstall)
		reload(Reload::STATE);
}

void GuiDownloader::update(int deltaTime)
{
	if (mBusy != nullptr)
	{
		mBusy->update(deltaTime);
		if (!isArriving() && mIsReady())
		{
			mBusy.reset();
			mDone();
		}
	}
	else
	{
		const Reload what = mReload.exchange(Reload::NOTHING);
		if (what != Reload::NOTHING)
			load(what);
	}

	GuiSettings::update(deltaTime); // (the last thing: it may be the end of the menu)
}

void GuiDownloader::render(const Transform4x4f& parentTrans)
{
	GuiSettings::render(parentTrans);

	if (mBusy != nullptr && !isArriving() && !isClosing())
		mBusy->render(parentTrans);
}

void GuiDownloader::beginList(bool keepCursor)
{
	mCursorToKeep = keepCursor ? mMenu.getCursorIndex() : -1;
	mMenu.clear();
}

void GuiDownloader::addContent(const Content& content, bool pictures)
{
	const bool pending = ContentInstaller::IsInQueue(mInstall, content.id) || ContentInstaller::IsInQueue(mUninstall, content.id);
	const std::string glyph = pending ? _U("\uF04B") : content.installed ? _U("\uF058") : _U("\uF019");

	ComponentListRow row;
	row.addElement(std::make_shared<DownloadRow>(mWindow, glyph, content.name, pending ? _("CURRENTLY IN DOWNLOAD QUEUE") : content.details, content.picture, pictures, pending), true);
	if (!pending)
		row.makeAcceptInputHandler([this, content] { showOptions(content); });

	mMenu.addRow(row, mMenu.size() == mCursorToKeep, false);
}

void GuiDownloader::endList()
{
	mMenu.removeLastRowIfGroup(false); // (nothing in it)

	if (mMenu.size() == 0)
	{
		const auto theme = ThemeData::getMenuTheme();
		ComponentListRow row;
		row.selectable = false;
		row.addElement(std::make_shared<TextComponent>(mWindow, _("No items"), theme->TextSmall.font, theme->Text.color, ALIGN_CENTER), true);
		mMenu.addRow(row, false, false);
	}

	mMenu.updateSize();
}

void GuiDownloader::showOptions(const Content& content)
{
	GuiSettings* options = new GuiSettings(mWindow, content.name, "", nullptr, true);
	options->setSubTitle(content.about);
	options->setTag("popup");

	options->addEntry(_U("\uF019 ") + (content.installed ? _("UPDATE") : _("INSTALL")), false, [this, options, content]
	{
		mWindow->displayNotificationMessage(_U("\uF019 ") + Utils::String::replace(_("'%s' ADDED TO DOWNLOAD QUEUE"), "%s", content.id));
		ContentInstaller::Enqueue(mWindow, mInstall, content.id);
		reload(Reload::STATE);
		options->close();
	});

	if (content.installed && !content.fixed)
		options->addEntry(_U("\uF014 ") + _("REMOVE"), false, [this, options, content]
		{
			remove(content);
			reload(Reload::STATE);
			options->close();
		});

	mWindow->pushGui(options);
}
