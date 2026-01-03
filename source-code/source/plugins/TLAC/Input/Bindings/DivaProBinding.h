#pragma once
#include "IInputBinding.h"
#include "../DivaPro/DivaPro.h"

namespace TLAC::Input
{
	class DivaProBinding : public IInputBinding
	{
	public:
		DivaProButton Button;

		DivaProBinding(DivaProButton button);
		~DivaProBinding();

		bool IsDown() override;
		bool IsTapped() override;
		bool IsReleased() override;
	};
}