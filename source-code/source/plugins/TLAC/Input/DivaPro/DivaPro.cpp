#pragma warning( disable : 4244 ) // Doesn't affect our usecase at all
#include "DivaPro.h"
#include "../../framework.h"
#include "DivaProButton.h"
#include "DivaProState.h"
#include <hidclass.h>
#include <stdio.h>
#include <thread>
#include <string>
#include <iostream>
#include "../../Utilities/Math.h"

using namespace TLAC::Utilities;

namespace TLAC::Input
{
	DivaPro *DivaPro::instance;

	DivaPro::DivaPro()
	{
		memset(outputBuffer, 0, sizeof(outputBuffer));
		outputBuffer[0] = 0x44;
		outputBuffer[1] = 0x4c;
		outputBuffer[2] = 0x61;
	}

	DivaPro::~DivaPro()
	{
		CloseHandle(hDeviceHandle);
	}

	bool DivaPro::TryInitializeInstance()
	{
		if (InstanceInitialized())
			return true;

		DivaPro *divapro = new DivaPro();

		BOOL success = divapro->Initialize();
		instance = success ? divapro : nullptr;

		if (!success)
			delete divapro;

		return success;
	}

	bool DivaPro::Initialize()
	{
		HDEVINFO hDevInfo = SetupDiGetClassDevs(&GUID_DEVINTERFACE_HID, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
		if (hDevInfo == INVALID_HANDLE_VALUE)
		{
			printf("[TLAC] DivaPro::Initialize(): SetupDiGetClassDevs returned INVALID_HANDLE_VALUE\n");
			return false;
		}
		LPCWSTR devPath = NULL;
		for (size_t i = 0;; i++)
		{
			SP_DEVICE_INTERFACE_DATA device_interface_data = {0};
			device_interface_data.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);
			BOOL success = SetupDiEnumDeviceInterfaces(
					hDevInfo,
					NULL,
					&GUID_DEVINTERFACE_HID,
					(DWORD)i,
					&device_interface_data);
			if (!success)
			{
				printf("[TLAC:DivaPro] SetupDiEnumDeviceInterfaces fail\n");
				break;
			}
			ULONG required_length = 0;
			success = SetupDiGetDeviceInterfaceDetail(
					hDevInfo,
					&device_interface_data,
					NULL,
					0,
					&required_length,
					NULL);

			UINT8 *interface_data = (UINT8 *)calloc(required_length, sizeof(UINT8));

			PSP_DEVICE_INTERFACE_DETAIL_DATA device_interface_detail_data = (PSP_DEVICE_INTERFACE_DETAIL_DATA)interface_data;
			device_interface_detail_data->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA);

			ULONG actual_length = required_length;
			success = SetupDiGetDeviceInterfaceDetail(
					hDevInfo,
					&device_interface_data,
					device_interface_detail_data,
					actual_length,
					&required_length,
					NULL);

			if (!success)
			{
				continue;
			}
			if (
					wcsstr(device_interface_detail_data->DevicePath, L"vid_1973") == 0 ||
					wcsstr(device_interface_detail_data->DevicePath, L"pid_8000") == 0)
			{
				continue;
			}
			devPath = device_interface_detail_data->DevicePath;
			break;
		}
		if (devPath == NULL)
		{
			SetupDiDestroyDeviceInfoList(hDevInfo);
			return false;
		}
		hDeviceHandle = CreateFile(
				devPath,
				GENERIC_READ | GENERIC_WRITE,
				FILE_SHARE_READ | FILE_SHARE_WRITE,
				NULL,
				OPEN_EXISTING,
				0,
				NULL);
		if (hDeviceHandle == INVALID_HANDLE_VALUE)
		{
			printf("[TLAC] DivaPro::Initialize(): Open device failed. %d\n", GetLastError());
			SetupDiDestroyDeviceInfoList(hDevInfo);
			return false;
		}
		SetupDiDestroyDeviceInfoList(hDevInfo);
		readerThread = std::thread(&DivaPro::ReaderThread, this);
		writerThread = std::thread(&DivaPro::WriterThread, this);
		return true;
	}

	void DivaPro::ReaderThread()
	{
		uint8_t localState[8];
		while (true) {
			ULONG len = 0;
			memset(localState, 0, sizeof(localState));
			BOOL bResult = ReadFile(hDeviceHandle, localState, sizeof(localState), &len, nullptr);
			if (!bResult)
			{
				printf("[TLAC] DivaPro::PollInput(): ReadFile failed. %d\n", GetLastError());
				return;
			}
			memcpy(pendingState.state, localState, sizeof(localState));
			//printf("[TLAC:DivaPro] localstate %d\n", localState[1]);
		}
	}

	void DivaPro::WriterThread()
	{
		while (true) {
			if (hasLedData) {
				hasLedData = false;
				memset(outputBuffer, 0, 49 * sizeof(uint8_t));
				//outputBuffer[3] &= 0x0F;															 // Reset Button LED
				//outputBuffer[3] |= (!(*buttonLed >> 1 & 0x0001)) << 4; // SQUARE
				//outputBuffer[3] |= (!(*buttonLed >> 3 & 0x0001)) << 5; // CIRCLE
				//outputBuffer[3] |= (!(*buttonLed & 0x0001)) << 6;			 // TRIANGLE
				//outputBuffer[3] |= (!(*buttonLed >> 2 & 0x0001)) << 7; // CROSS
				int i = 1;
				bool writerState = false;
				// 0: RG
				// 1 : BR
				// 2 : GB
				for (int n = 0; n < 32; n++)
				{
					// LED number + 3 bytes header + color offset
					//printf("b%d r%d g%d  ", sliderLedData[n * 3 + 1], sliderLedData[n * 3 + 2], sliderLedData[n * 3 + 3]);
					uint8_t red_8 = sliderLedData[n * 3 + 2];
					uint8_t green_8 = sliderLedData[n * 3 + 3];
					uint8_t blue_8 = sliderLedData[n * 3 + 1];

					// Diva Pro uses 4 bit colors
					uint8_t red = ConvertRange(0x00, 0xFF, 0x00, 0x0F, red_8);
					uint8_t green = ConvertRange(0x00, 0xFF, 0x00, 0x0F, green_8);
					uint8_t blue = ConvertRange(0x00, 0xFF, 0x00, 0x0F, blue_8);
					if (red == 0 && red_8 > 0) red++;
					if (blue == 0 && blue_8 > 0) blue++;
					if (green == 0 && green_8 > 0) green++;

					// EVIL bit hackery
					if (writerState) {
						// XR|GB
						outputBuffer[i] |= red << 4;
						i++;
						outputBuffer[i] |= green;
						outputBuffer[i] |= blue << 4;
						i++;
					}
					else {
						// RG|B
						outputBuffer[i] |= red;
						outputBuffer[i] |= green << 4;
						i++;
						outputBuffer[i] |= blue;
					}
					writerState = !writerState;

					//outputBuffer[(31 - n) * 3 + 2] = sliderLedData[n * 3 + 1]; // BLUE
					//outputBuffer[(31 - n) * 3 + 1] = sliderLedData[n * 3 + 2]; // RED
					//outputBuffer[(31 - n) * 3 + 0] = sliderLedData[n * 3 + 3]; // GREEN
				}
				ULONG len = 0;
				BOOL bResult = WriteFile(hDeviceHandle, outputBuffer, sizeof(outputBuffer), &len, NULL);
				if (!bResult)
				{
					printf("[TLAC] DivaPro::SetLED(): WriteFile failed. %d\n", GetLastError());
					return;
				}
			}
			Sleep(8.3);
		}
	}

	bool DivaPro::PollInput()
	{
		lastState = currentState;
		currentState = pendingState;

		SetLED();
		return true;
	}

	bool DivaPro::SetLED()
	{
		if (*sliderLedInit && !sliderLedData)
		{
			sliderLedData = reinterpret_cast<UCHAR*>(*(uint64_t*)(0x14cc5de40 + 0x68) + 0x189c);
		}
		if (sliderLedData)
		{
			//memcpy(pendingSliderLedData, sliderLedData, sizeof(pendingSliderLedData));
			hasLedData = true;
		}
		return true;
	}

	bool DivaPro::IsDown(DivaProButton button)
	{
		switch (button)
		{
		case DivaProButton::DVP_L1:
			return (currentState.state[1] >> 4) & 1;
		case DivaProButton::DVP_L2:
			return (currentState.state[1] >> 5) & 1;
		case DivaProButton::DVP_L3:
			return (currentState.state[1] >> 6) & 1;
		case DivaProButton::DVP_R1:
			return (currentState.state[2] >> 0) & 1;
		case DivaProButton::DVP_R2:
			return (currentState.state[2] >> 1) & 1;
		case DivaProButton::DVP_R3:
			return (currentState.state[2] >> 2) & 1;
		case DivaProButton::DVP_TRIANGLE:
			return (currentState.state[1] >> 0) & 1;
		case DivaProButton::DVP_SQUARE:
			return (currentState.state[1] >> 1) & 1;
		case DivaProButton::DVP_CROSS:
			return (currentState.state[1] >> 3) & 1;
		case DivaProButton::DVP_CIRCLE:
			return (currentState.state[1] >> 2) & 1;
		case DivaProButton::DVP_PAD:
			return (currentState.state[3] >> 0) & 1;
		case DivaProButton::DVP_OPTION:
			return (currentState.state[3] >> 1) & 1;
		case DivaProButton::DVP_SHARE:
			return (currentState.state[3] >> 2) & 1;
		case DivaProButton::DVP_HOME:
			return (currentState.state[3] >> 3) & 1;
		}
		return false;
	}

	bool DivaPro::IsUp(DivaProButton button)
	{
		return !IsDown(button);
	}

	bool DivaPro::IsTapped(DivaProButton button)
	{
		return IsDown(button) && WasUp(button);
	}

	bool DivaPro::IsReleased(DivaProButton button)
	{
		return IsUp(button) && WasDown(button);
	}

	bool DivaPro::WasDown(DivaProButton button)
	{
		switch (button)
		{
		case DivaProButton::DVP_L1:
			return (lastState.state[1] >> 4) & 1;
		case DivaProButton::DVP_L2:
			return (lastState.state[1] >> 5) & 1;
		case DivaProButton::DVP_L3:
			return (lastState.state[1] >> 6) & 1;
		case DivaProButton::DVP_R1:
			return (lastState.state[2] >> 0) & 1;
		case DivaProButton::DVP_R2:
			return (lastState.state[2] >> 1) & 1;
		case DivaProButton::DVP_R3:
			return (lastState.state[2] >> 2) & 1;
		case DivaProButton::DVP_TRIANGLE:
			return (lastState.state[1] >> 0) & 1;
		case DivaProButton::DVP_SQUARE:
			return (lastState.state[1] >> 1) & 1;
		case DivaProButton::DVP_CROSS:
			return (lastState.state[1] >> 3) & 1;
		case DivaProButton::DVP_CIRCLE:
			return (lastState.state[1] >> 2) & 1;
		case DivaProButton::DVP_PAD:
			return (lastState.state[3] >> 0) & 1;
		case DivaProButton::DVP_OPTION:
			return (lastState.state[3] >> 1) & 1;
		case DivaProButton::DVP_SHARE:
			return (lastState.state[3] >> 2) & 1;
		case DivaProButton::DVP_HOME:
			return (lastState.state[3] >> 3) & 1;
		}
		return false;
	}

	bool DivaPro::WasUp(DivaProButton button)
	{
		return !WasDown(button);
	}

	uint32_t DivaPro::GetSlider()
	{
		uint32_t i = 0;
		i = currentState.state[7] << 24;
		i |= currentState.state[6] << 16;
		i |= currentState.state[5] << 8;
		i |= currentState.state[4];
		// Reverse the bit order of uint32
		i = (i & 0xaaaaaaaa) >> 1 | (i & 0x55555555) << 1;
		i = (i & 0xcccccccc) >> 2 | (i & 0x33333333) << 2;
		i = (i & 0xf0f0f0f0) >> 4 | (i & 0x0f0f0f0f) << 4;
		i = (i & 0xff00ff00) >> 8 | (i & 0x00ff00ff) << 8;
		return i >> 16 | i << 16;
	};
}
