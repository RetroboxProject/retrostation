#include "components/PageHeader.h"

#include "ThemeData.h"
#include "UiMetrics.h"
#include "Window.h"
#include "components/RoundButton.h"
#include "renderers/Renderer.h"
#include "views/MainTabs.h"

// (the texts stop before the right end, where Android's bar has the controllers under it)
static const float END = 0.9f;

PageHeader::PageHeader(Window* window, const std::string& title, const std::function<void()>& back)
	: GuiComponent(window), mTitle(window), mDetail(window)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	const float top = UiMetrics::titleTop(), height = UiMetrics::titleHeight();
	const float left = UiMetrics::titleLeft(back != nullptr);

	if (back != nullptr)
		mBack = makeButton(":/icons/arrow-left-line.svg", back, UiMetrics::pageMargin());

	mTitle.setFont(UiMetrics::titleFont());
	mTitle.setColor(ThemeData::getMenuTheme()->Title.color);
	mTitle.setVerticalAlignment(ALIGN_CENTER);
	mTitle.setPosition(left, top);
	mTitle.setText(title);
	mTitle.setSize(std::min(std::ceil(mTitle.getFont()->sizeText(title).x()) + 1.0f, end() - left), height);
	mTitle.scrollIfLong();
	addChild(&mTitle);

	mDetail.setFont(UiMetrics::titleFont(0.6f));
	mDetail.setColor(faintText(0xA8));
	mDetail.setVerticalAlignment(ALIGN_CENTER);
	mDetail.setPosition(right(), top);
	addChild(&mDetail);
}

PageHeader::~PageHeader()
{
}

std::unique_ptr<RoundButton> PageHeader::makeButton(const std::string& icon, const std::function<void()>& action, float x)
{
	const float side = UiMetrics::backButtonSide();
	auto button = std::unique_ptr<RoundButton>(new RoundButton(mWindow, icon, action));
	button->setPosition(x, std::round(UiMetrics::titleTop() + (UiMetrics::titleHeight() - side) / 2.0f));
	button->setSize(side, side);
	addChild(button.get());
	return button;
}

void PageHeader::setAction(const std::string& icon, const std::function<void()>& action)
{
	const float edge = Renderer::getTopInset() > 0 ? end() : mSize.x() - UiMetrics::pageMargin(); // (see END)
	mAction = makeButton(icon, action, std::round(edge - UiMetrics::backButtonSide()));
}

float PageHeader::end() const
{
	return mAction != nullptr ? mAction->getPosition().x() - UiMetrics::titleHeight() * 0.3f : END * mSize.x();
}

void PageHeader::setDetail(const std::string& detail)
{
	mDetail.setSize(end() - right(), UiMetrics::titleHeight());
	mDetail.setText(detail);
	mDetail.scrollIfLong();
}

float PageHeader::right() const
{
	return mTitle.getPosition().x() + mTitle.getSize().x() + UiMetrics::titleHeight() * 0.6f;
}

void PageHeader::render(const Transform4x4f& parentTrans)
{
	const Transform4x4f trans = parentTrans * getTransform();
	if (mOverPicture)
	{
		const float bottom = UiMetrics::pageTop();
		const auto theme = ThemeData::getMenuTheme();
		Renderer::setMatrix(trans);
		Renderer::drawRect(0.0f, 0.0f, mSize.x(), bottom, (theme->getPageEdgeColor() & 0xFFFFFF00) | 0xD0);
		Renderer::drawRect(0.0f, bottom, mSize.x(), 1.0f, (theme->Text.color & 0xFFFFFF00) | 0x40);
	}
	else
		drawViewBackground(trans, mSize.x(), mSize.y());

	GuiComponent::render(parentTrans);

	// (as the pages of the menus: the help is under what is pushed over the main view)
	if (mWindow->peekGui() == getParent())
		mWindow->renderHelpPromptsEarly(parentTrans);
}
