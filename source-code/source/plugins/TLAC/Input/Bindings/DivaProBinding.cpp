#include "DivaProBinding.h"

namespace TLAC::Input
{
	#define DivaProInstanceCheckDefault(checkFunc) (DivaPro::InstanceInitialized() ? DivaPro::GetInstance()->checkFunc : false)

	DivaProBinding::DivaProBinding(DivaProButton button) : Button(button)
	{
	}

	DivaProBinding::~DivaProBinding()
	{
	}

	bool DivaProBinding::IsDown()
	{
		return DivaProInstanceCheckDefault(IsDown(Button));
	}

	bool DivaProBinding::IsTapped()
	{
		return DivaProInstanceCheckDefault(IsTapped(Button));
	}

	bool DivaProBinding::IsReleased()
	{
		return DivaProInstanceCheckDefault(IsReleased(Button));
	}
}