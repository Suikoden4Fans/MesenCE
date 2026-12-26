#pragma once
//Takes the place of shell/libretro/option_lr.h (included by cfg/option.h, inside of the namespace "config").
//The options only have the values that DreamcastCore gives them, and those that the engine needs for some games (override).

class Settings
{
private:
	std::vector<BaseOption*> options;

	template<typename T, bool>
	friend class Option;

public:
	//Forgets the values that were needed for the last game
	void reset()
	{
		for(BaseOption* option : options) {
			option->reset();
		}
	}

	void load(bool gameSpecific) {}
	void save() {}
	void setGameId(const std::string& gameId) {}
	bool hasPerGameConfig() const { return false; }
	void setPerGameConfig(bool perGameConfig) {}

	static Settings& instance()
	{
		static Settings* _instance = new Settings();
		return *_instance;
	}
};

template<typename T, bool PerGameOption = true>
class Option : public BaseOption
{
protected:
	T value;
	T baseValue;
	bool overridden = false;

public:
	Option(const std::string& name, T defaultValue = T()) : value(defaultValue), baseValue(defaultValue)
	{
		Settings::instance().options.push_back(this);
	}

	void reset() override
	{
		value = baseValue;
		overridden = false;
	}

	void load() override {}
	void save() const override {}

	T& get() { return value; }
	void set(T v) { value = v; }

	//The value for all games
	void setBase(T v)
	{
		baseValue = v;
		if(!overridden) {
			value = v;
		}
	}

	void override(T v)
	{
		overridden = true;
		value = v;
	}

	bool isReadOnly() const { return overridden; }

	explicit operator T() const { return value; }
	operator T&() { return value; }
	T& operator=(const T& v) { set(v); return value; }
};

using IntOption = Option<int>;

extern IntOption TextureUpscale;
extern IntOption MaxFilteredTextureSize;
extern IntOption PerPixelLayers;
extern IntOption Sh4Clock;
extern Option<bool> PowerVR2Filter;
