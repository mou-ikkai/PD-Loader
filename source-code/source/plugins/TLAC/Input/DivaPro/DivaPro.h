#pragma once
#include "../IInputDevice.h"
#include "DivaProState.h"
#include "DivaProButton.h"
#include <SetupAPI.h>
#include <initguid.h>
#include <usbiodef.h>
#include <winusb.h>
#include <thread>

namespace TLAC::Input
{

	class DivaPro : public IInputDevice
	{
	public:
		DivaPro();
		~DivaPro();

		static bool TryInitializeInstance();

		bool Initialize();
		bool PollInput() override;
		bool SetLED();
		bool IsDown(DivaProButton button);
		bool IsUp(DivaProButton button);
		bool IsTapped(DivaProButton button);
		bool IsReleased(DivaProButton button);

		bool WasDown(DivaProButton button);
		bool WasUp(DivaProButton button);
		uint32_t GetSlider();
		static inline bool InstanceInitialized() { return instance != nullptr; };
		static inline DivaPro *GetInstance() { return instance; };
		static inline void DeleteInstance()
		{
			delete instance;
			instance = nullptr;
		};

	private:
		static DivaPro *instance;
		DivaProState lastState;
		DivaProState currentState;
		size_t bufferSize;
		HANDLE hDeviceHandle;
		uint8_t outputBuffer[49];
		int *buttonLed = reinterpret_cast<int *>(0x14119b950);
		uint64_t *partionLed = reinterpret_cast<uint64_t *>(*(uint64_t *)0x140eda330 + 0xc9);
		uint64_t *sliderLedInit = reinterpret_cast<uint64_t *>((uint64_t *)0x14cc5dea8);
		bool hasLedData = false;
		UCHAR *sliderLedData = nullptr;
		std::thread writerThread;
		std::thread readerThread;
		DivaProState pendingState;
		void ReaderThread();
		void WriterThread();
	};
}
