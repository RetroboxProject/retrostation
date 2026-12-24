#include "components/PageHeader.h"

#include "ThemeData.h"
#include "UiMetrics.h"
#include "Window.h"
#include "components/RoundButton.h"
#include "renderers/Renderer.h"
#include "views/MainTabs.h"

PageHeader::PageHeader(Window* window, const std::string& title, const std::function<void()>& back)
	: GuiComponent(window), mTitle(window), mDetail(window)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	const float top = UiMetrics::titleTop(), height = UiMetrics::titleHeight();
	const float left = UiMetrics::titleLeft(back != nullptr);

	if (back != nullptr)
	{
		const float side = UiMetrics::backButtonSide();
		mBack = std::unique_ptr<RoundButton>(new RoundButton(window, ":/menu/back.svg", back));
		mBack->setPosition(UiMetrics::pageMargin(), std::round(top + (height - side) / 2.0f));
		mBack->setSize(side, side);
		addChild(mBack.get());
	}

	mTitle.setFont(UiMetrics::titleFont());
	mTitle.setColor(ThemeData::getMenuTheme()->Title.color);
	mTitle.setVerticalAlignment(ALIGN_CENTER);
	mTitle.setPosition(left, top);
	mTitle.setText(title);
	mTitle.setSize(std::ceil(mTitle.getFont()->sizeText(title).x()) + 1.0f, height);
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

void PageHeader::setDetail(const std::string& detail)
{
	// (it stops before the right end, where Android's bar has the controllers under it)
	mDetail.setSize(Renderer::getScreenWidth() * 0.9f - right(), UiMetrics::titleHeight());
	mDetail.setText(detail);
}

float PageHeader::right() const
{
	return mTitle.getPosition().x() + mTitle.getSize().x() + UiMetrics::titleHeight() * 0.6f;
}

void PageHeader::render(const Transform4x4f& parentTrans)
{
	drawViewBackground(parentTrans * getTransform(), mSize.x(), mSize.y());
	GuiComponent::render(parentTrans);

	// (as the pages of the menus: the help is under what is pushed over the main view)
	if (mWindow->peekGui() == getParent())
		mWindow->renderHelpPromptsEarly(parentTrans);
}
