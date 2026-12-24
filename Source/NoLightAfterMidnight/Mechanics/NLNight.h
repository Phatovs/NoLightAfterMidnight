#pragma once

#include "CoreMinimal.h"

class UWorld;

// Oyun hep gecedir: level'in ışığı gündüz ayarındaysa (güçlü güneş, sabit pozlama yok) MainLevel'daki
// karanlık, sisli gece görüntüsüne çevirir. Gece ışıklı level'lere dokunmaz. Yalnız oyun sırasında; level dosyası değişmez.
namespace NLNight
{
	// true: level gündüzdü, geceye çevrildi
	bool Ensure(UWorld* World);
}
