#pragma once

class FNavDataGenerator
{
public:
	virtual ~FNavDataGenerator() = default;

	virtual bool RebuildAll() { return false; }
	
	virtual void CancelBuild() {};

	virtual void OnNavigationBoundsChanged() {};
};