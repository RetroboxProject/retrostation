#pragma once
#ifndef ES_APP_COMPONENTS_CONTROLLERACTIVITY_COMPONENT_H
#define ES_APP_COMPONENTS_CONTROLLERACTIVITY_COMPONENT_H

#include "renderers/Renderer.h"
#include "GuiComponent.h"
#include "resources/Font.h"
#include "utils/Platform.h"
#include "watchers/WatchersManager.h"

#include <atomic>

class TextureResource;
class TextComponent;

class ControllerActivityComponent : public GuiComponent, IWatcherNotify
{
public:
	enum ActivityView : unsigned int
	{
		CONTROLLERS = 1,
		BATTERY = 2,
		NETWORK = 4,
		PLANEMODE = 8
	};

	ControllerActivityComponent(Window* window);
	~ControllerActivityComponent();

	std::string getThemeTypeName() override { return "controllerActivity"; }

	void onSizeChanged() override;
	void onPositionChanged() override;

	// Multiply all pixels in the image by this color when rendering.
	void setColorShift(unsigned int color);

	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	bool input(InputConfig* config, Input input) override;

	virtual void applyTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& element, unsigned int properties) override;

	// The glyphs of a controller, a gun and a wheel, set by the code and not by a theme
	void setTextures(const std::string& pad, const std::string& gun, const std::string& wheel);

	void setSpacing(float spacing) { mSpacing = spacing; }
	void setHorizontalAlignment(Alignment align) { mHorizontalAlignment = align; }
	void setClock(const std::shared_ptr<TextComponent>& clock) { mClock = clock; }
	
	void setActivityColor(unsigned int color) { mActivityColor = color; }
	void setHotkeyColor(unsigned int color) { mHotkeyColor = color; }
	
	bool hasBattery() { return mBatteryInfo.hasBattery; }

	void OnWatcherChanged(IWatcher* component) override;

protected:
	virtual void	init();

	unsigned int	mView;

protected:
	Vector2f	getTextureSize(std::shared_ptr<TextureResource> texture);
	int			renderTexture(float x, float w, std::shared_ptr<TextureResource> texture, unsigned int color);

	float mSpacing;
	Alignment mHorizontalAlignment;

	unsigned int mColorShift;
	unsigned int mActivityColor;
	unsigned int mHotkeyColor;

protected:
	// Pads
	std::shared_ptr<TextureResource> mPadTexture;	
	std::shared_ptr<TextureResource> mGunTexture;
  	std::shared_ptr<TextureResource> mWheelTexture;

	class PlayerPad
	{
	public:
		PlayerPad()
		{
			reset();
		}
	
		int  index;
		bool isWheel;
		int  batteryLevel;
		int  keyState;
		int  timeOut;

		std::shared_ptr<TextCache>	batteryText;

		std::string batteryTextValue;
		int batteryTextSize;

		void reset()
		{
			index = -1;
			isWheel = false;
			batteryLevel = -1;
			keyState = 0;
			timeOut = 0;
		}
	};

	PlayerPad mPads[MAX_PLAYERS];

protected:
	// Network info
	std::shared_ptr<TextureResource> mNetworkImage;	
    std::shared_ptr<TextureResource> mPlanemodeImage;
	bool mNetworkConnected;
  	bool mPlanemodeEnabled;

protected:
	// Battery info
	int mBatteryTextX;

	Utils::Platform::BatteryInformation mBatteryInfo;
	std::atomic<bool> mBatteryInfoChanged; // (the watcher has a thread of its own)

	std::shared_ptr<TextureResource> mBatteryImage;
	std::shared_ptr<Font>			 mBatteryFont;
	std::shared_ptr<TextCache>		 mBatteryText;
	std::shared_ptr<TextComponent> mClock;

	std::string mCurrentBatteryTexture;
	
	void updateBatteryInfo();

	std::string mIncharge;
	std::string mFull;
	std::string mAt75;
	std::string mAt50;
	std::string mAt25;
	std::string mEmpty;
};

#endif // ES_APP_COMPONENTS_RATING_COMPONENT_H
