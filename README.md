# RDR2-VR

Red Dead Redemption 2 için sıfırdan yazılmış, açık kaynak bir VR modu. Hikaye modu içindir.
*An open-source VR mod for Red Dead Redemption 2 (story mode), written from scratch.*

> Deneysel bir projedir. Rockstar Games ile bir bağlantısı yoktur. **Sadece hikaye modunda kullanın.** Online'da mod kullanmak ban sebebidir.

## Özellikler
- **OpenXR ile VR:** SteamVR, Steam Link ve Quest (Oculus) ile çalışır.
- **Kafa takibi:** Görüntü iki gözde sırayla çizilir ve 3D görünür. İsterseniz tek görüntü moduna geçebilirsiniz, o modda görüntü titremez.
- **Sinema ekranı:** Menülerde ve ara sahnelerde görüntü önünüzde sabit duran dev bir ekranda gösterilir.
- **Kontroller:**
  - Sol joystick ile yürüme ve at sürme.
  - Sağ joystick ile dönme.
  - Sol joystick'e basarak görüntüyü ortalama.
- **At:** Dizgini vurur gibi elinizi hızla aşağı indirince at hızlanır.
- **Silah:** Sağ kavrama tuşuyla nişan alırsınız, tetikle ateş edersiniz. Nişan kolun gösterdiği yöne gider.
- **Eller:** Karakterin elleri sizin ellerinizi takip eder (deneysel).
- **Ayarlar:** Her şey `RDR2-VR.ini` dosyasından değiştirilebilir.
- **Resmi SDK gerekmez:** ScriptHookRDR2 bağlantısı `src/shook.h` dosyasında. Kullanılan oyun fonksiyonlarının kodları [alloc8or/rdr3-nativedb-data](https://github.com/alloc8or/rdr3-nativedb-data) veritabanından doğrulandı.

## Kurulum
1. [ScriptHookRDR2](http://www.dev-c.com/rdr2/scripthookrdr2/)'yi indirin. İçinden `ScriptHookRDR2.dll` ve `dinput8.dll` dosyalarını oyun klasörüne koyun.
2. `RDR2-VR.asi` ve `RDR2-VR.ini` dosyalarını oyun klasörüne kopyalayın.
3. Oyunda Ayarlar > Grafik bölümünden API olarak **DirectX 12** seçin ve **HDR'yi kapatın**.
4. SteamVR'yi (veya Oculus uygulamasını) açın, sonra oyunu başlatın. Hikaye modunda **F8**'e basın.

Bir sorun olursa oyun klasöründeki `RDR2-VR.log` dosyasına bakın.

## Derleme
Gerekenler: Visual Studio 2022+ (C++ masaüstü geliştirme bileşeni) ve CMake. MinHook ve OpenXR SDK derleme sırasında otomatik indirilir.

```
cmake -B build -A x64
cmake --build build --config Release
```

Çıktı dosyası: `build/Release/RDR2-VR.asi`

## Kontroller
| Kol | Ne yapar |
|---|---|
| Kafa | Etrafa bakma |
| Sol joystick | Yürüme / at sürme |
| Sağ joystick | Dönme |
| Sol joystick'e basma | Görüntüyü ortalama |
| Elini hızla aşağı indirme (atta) | Atı hızlandırma |
| Sağ kavrama | Nişan alma |
| Sağ tetik | Ateş etme |
| F8 (klavye) | VR'ı açma / kapatma |

## Bilinen sınırlar
- İki göz sırayla çizildiği için her göz oyunun FPS'inin yarısını görür.
- Karakterin ellerinin sizin ellerinizi takip etmesi deneyseldir. `IKLeft`/`IKRight` ayarları gerekebilir.
- Sadece DirectX 12 desteklenir, Vulkan desteklenmez.

## Lisans
MIT. Kullanılan kütüphaneler: [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2), [OpenXR SDK](https://github.com/KhronosGroup/OpenXR-SDK) (Apache-2.0).
ScriptHookRDR2, Alexander Blade'e aittir ve bu depoda yer almaz.
