#pragma once

struct FPoseContext;
class UAnimSequence;
class ATPSCPPCharacter;

struct FWallTuckPose
{
	void Prepare(const ATPSCPPCharacter* Character);
	bool IsActive() const { return Clip && Phase > 0.f; }
	void Apply(FPoseContext& Output) const;

private:
	UAnimSequence* Clip = nullptr;
	float Phase = 0.f;
};
