# Micro, décodage vidéo matériel et Safari au GPU (iOS 27, S10)

Demande du propriétaire du 9 décembre 2026. Cette page dit ce que le S10 a, ce qu'apportent HakiOS et Scion, et
l'ordre des étapes. Chaque étape sur le téléphone demande l'accord du propriétaire (flash de BOOT ou de SYSTEM).

## 1. Micro

### Ce que le S10 a (DTS `exynos9820-beyond1lte_eur_open_26.dts`)

| Élément | S10 | Source |
|---|---|---|
| Codec | Cirrus CS47L93 (`cirrus,cs47l93`) sur `spi@10470000` (fragment 79, SPI2), CS sur `gpp0-7` fonction 2, reset `gpg1-0` | DTS l. 5970-6010 |
| Micro principal | numérique, DMIC1 sur IN3L, alimenté par MICBIAS1A | `samsung,routing` : `"DMIC1", "MICBIAS1A", "IN3L", "DMIC1"` |
| Second micro | DMIC2 sur IN4L, MICBIAS1B | même ligne |
| Micro du casque | IN1BL, MICBIAS2A | même ligne |
| Alimentations | AVDD, DBVDD1, CPVDD1 : LDO17M `vdd_pmic_codec_1p8` (toujours allumé) ; DCVDD, CPVDD2 : LDO18M `vdd_codec_1p2`, 1,2 V, pas toujours allumé | DTS l. 5595-5614 |
| PMIC | S2MPS19, via ACPM : canal IPC 2, canal speedy 0 | DTS l. 5268-5271 |
| Horloges du codec | `cirrus,fll1-refclk` MCLK1 26 MHz, sysclk 98,304 MHz | DTS l. 1650-1656 |
| Lien codec-ABOX | UAIF0 en I2S, vers l'AIF1 du codec | DTS l. 1995-2005 |
| MICVDD | 3,0 V | DTS l. 6062 |

Le S9 de Scion a exactement la même topologie : DMIC1 sur IN3L, MICBIAS1A, UAIF0 vers AIF1, enregistrement par WDMA1.

### Ce qu'on reprend

- `Scion-Project/hackios-xnu-kernel`, `drivers/audio/codec/hakios.cs47l93.c` : les étapes du codec (alimentation,
  identifiant, FLL, horloge système, MICVDD, MICBIAS1/1A, IN3L, AIF1), registre par registre.
- Le même dépôt, `drivers/audio/abox/hakios.exynos_abox.c`, `abox_mic=1` : UAIF0 et WDMA1, puis `/dev/hakios-mic`.
- Le plug-in audio v3 (`userland/hakios-audio`) lit déjà `/dev/hakios-mic` et annonce les quatre canaux d'iOS 27.

### Ce qui manque chez nous

- Un accès au PMIC par ACPM : `platform/s10/kernel/B2LACPM.h` ne fait que le DVFS (canal 5). Il faut le canal 2 pour
  allumer LDO18M. Le modèle : `hakios.exynos_acpm.c` de Scion.
- Un SPI : aucun pilote SPI dans le noyau. Le plus sûr est de piloter les broches à la main, comme pour l'I2C des
  amplis (B1L-0211). Les broches de SPI2 hors CS (`gpp0-4..6`) sont à vérifier : le DTS de la carte ne les nomme pas
  (le `.dtsi` du SoC manque). → `docs/OPEN_QUESTIONS.md`.
- UAIF0 et WDMA côté ABOX : `drivers/audio/B2LAudio.h` ne fait qu'UAIF1 et RDMA0.

### Étapes (boot-arg `b2l_mic=N`, désactivé par défaut)

1. Lecture seule : PMU, CMU_PERIC0, broches `gpp0` et `gpg1`, état de LDO17M et LDO18M.
2. LDO18M allumé, reset relâché, identifiant du codec lu par SPI (0x6364 attendu pour un CS47L93 / CS47L92).
3. FLL1 et horloge système à 48 kHz.
4. MICVDD, MICBIAS1/1A, IN3L : niveau du micro dans le journal, une ligne par seconde.
5. AIF1 esclave, UAIF0 maître, WDMA1 dans un anneau : quelques secondes enregistrées et envoyées au Mac.
6. `/dev/hakios-mic` pour iOS.

## 2. Décodage vidéo matériel

- Scion a un pilote MFC pour l'Exynos 9810 (`drivers/media/mfc/hakios.exynos_mfc.c`, 1365 lignes) et un pont vers
  VideoToolbox (`userland/src/mfc_vt.m`, `mfc_decoder.c`).
- Le S10 a un 9820 : MFC d'une autre version. Le nœud MFC n'est pas dans le DTS de la carte, il faut l'adresse, les
  horloges, le domaine d'alimentation et le firmware MFC d'Android.
- Après le micro.

## 3. Safari au GPU

- Le plug-in Metal refuse le GPU à `com.apple.WebKit.GPU` depuis B1L-0294 : les pages sortaient blanches.
- Rien de prêt chez HakiOS ni chez Scion. Première étape : `b2l_gpu_all=1` pour revoir le défaut, le corriger, puis
  rendre le GPU à WebKit.

## B1L-0496 (première fournée)

- Micro : `drivers/audio/B2LMic.h`, boot-arg `b2l_mic` (2 par défaut). Étape 1 en lecture seule ; étape 2 allume LDO18M
  par ACPM si besoin (`b2l_pmic_rw` dans `B2LCPU.cpp`), relâche le reset, lit l'identifiant du codec par SPI piloté à
  la main, puis remet tout comme avant. Les registres viennent des sources Samsung du 9820 (LineageOS).
- Vidéo : `drivers/media/B2LMfc.h`, boot-arg `b2l_mfc` (1 par défaut) : état du domaine `pd-mfc` seulement.
  `b2l_mfc=2` lit aussi les registres de version si le domaine est allumé.
- Safari : Metal v182 rend le GPU à `com.apple.WebKit.GPU` (`b2l_gpu_webkit=0` le retire) et envoie dans le journal
  les shaders `path_*` de SpringBoard (icônes du Centre de contrôle).

### Résultats de 0496 (journal `out/logs/kernel-0496-ios27.log`)

- Micro, étape 1 : S-Boot laisse `gpp0` en entrée (fonction 0, pas SPI), le codec en reset (`gpg1-0` bas) et LDO18M
  éteint (L18CTRL 0x28 : 1,2 V réglé, enable 0).
- Micro, étape 2 : LDO18M allumé, reset relâché, le registre 0 répond **0x6371** (CS47L92/93), le registre 1 0x0001.
  Les broches du SPI piloté à la main sont donc les bonnes. Tout a été remis comme avant.
- MFC : `pd-mfc` conf=1 status=1. Le test « allumé » de `B2LMfc.h` vient du S9 ([3:0] = 0xF) et dit « off » ; sur le
  9820, B2LAudio.h lit le bit 0 seul pour `pd-aud`. À trancher avant `b2l_mfc=2` (une lecture d'un bloc sans horloge
  peut bloquer le bus).
- Icônes : les shaders `path_*` de SpringBoard sont arrivés par la console. `path_interior_fragment` écrit
  (0, ±1 selon `front_facing`) dans la cible 1, `path_distance_fragment` (0, couverture du bord). Le correctif du sens
  des faces est dans 0497 / Metal v183.

### Icônes après 0497 (propriétaire : « Toujours pas réglé »)

Le jeu v183 est bien chargé (noyau et bundle `B2LMetalv183`), le sens des faces n'était donc pas la seule cause.
Ce que disent les `B2L PIPESHAPE` de SpringBoard et d'iconservicesagent pour les deux passes :

| Passe | Cible 1 | Mélange | Masque | Opération |
|---|---|---|---|---|
| `path_interior_fragment` | format 105 (RG32Float) | oui, 1/1 | 4 (vert seul) | addition (0) |
| `path_distance_fragment` | format 105 (RG32Float) | oui, 1/1 | 4 (vert seul) | max (4) |

Le remplissage est donc la somme des ±1 dans le canal vert d'une cible RG32Float, et le bord un max dans le même canal.
Panfrost ne mélange aucun format flottant en matériel (`panfrost_blendable_formats` n'en a pas) : il passe par un
« blend shader » qui relit la cible. C'est la piste suivante : vérifier sur le téléphone, avec un dessin de test
(`metal_drv_test.m`), qu'une addition dans RG32Float avec le masque vert donne bien la somme. Non vérifié.

### B1L-0498 (flashé, pas encore démarré)

RG32Float est stocké en RG16Float (`pixel_format()` d'`air_metal.c`, boot-arg `b2l_rg32f=1` pour revenir), Metal v184,
noyau 0498. SYSTEM et BOOT flashés et relus, téléphone laissé sous TWRP. Journal de 0497 : `out/logs/kernel-0497-ios27.log`.

### Icônes après 0498 (propriétaire : « toujours »)

Ni le sens des faces (0497) ni RG16Float (0498) ne remplissent les symboles. Les shaders de RenderBox sont lisibles dans
l'IPSW (`OS.dmg`, `RenderBox.framework/default.metallib`, jamais commité). Une icône se fait en trois passes :
`path_interior` (somme des ±1 dans le vert de la cible 1), `path_distance` (max du bord), puis
`accumulator_color_fragment`, qui relit la cible 1 par framebuffer fetch. Dans `accumulator_shape` (mode 2) :
`floor(y)` est le nombre d'enroulements, testé par `air.convert.u.i1.f.f32` (≠ 0, que notre `air_intrinsics.c`
traduit bien) ; `fract(y)` est la couverture du bord. Le signe des enroulements ne compte donc pas, et les deux
correctifs n'y pouvaient rien. Restent à mesurer sur le téléphone : que la passe `path_interior` (triangles instanciés,
masque vert, addition) écrit bien dans la cible 1, et ce que le framebuffer fetch de la cible 1 relit.

### Mesure de 0499 (`B2L COV`, Metal v185)

Après un redémarrage de SpringBoard et l'ouverture du Centre de contrôle, pour chaque forme (cibles 844x299 et 689x298,
en RG16Float) :

| Moment | Pixels non nuls | Pixels ≥ 0,99 | Min | Max |
|---|---|---|---|---|
| avant `path_distance` | 0 | 0 | 0 | 0 |
| après `path_distance` | 237 120 | 0 | 0,0039 | 0,5 |
| après `path_interior` | 237 120 | 121 886 | 0,0039 | 1,5 |
| après `accumulator_color` | 0 | 0 | 0 | 0 |

La couverture est juste avant la dernière passe : bord entre 0 et 0,5, intérieur 1 à 1,5. La passe
`accumulator_color_fragment` la relit puis la remet à 0 (attendu). Dans `accumulator_shape`, tous les modes donnent 1
pour une couverture de 1 : si l'intérieur sort vide, la faute est dans ce que cette passe relit (framebuffer fetch de la
cible 1) ou dans `composite`. Les lignes ne disent pas quel processus dessine ; les icônes du Centre de contrôle passent
peut-être par iconservicesagent (`accumulator_coverage_fragment`). Prochaine mesure : la couleur écrite par
l'accumulateur (cible 0) aux pixels intérieurs et aux pixels de bord, avec le nom du processus.

### B1L-0500 measurement (10 December 2026)

- The symbols are drawn by **iconservicesagent**, in small targets (21x17 to 33x26), with
  `path_exterior_fragment`, `path_interior_fragment` and then `accumulator_coverage_fragment` (not
  `accumulator_color_fragment`). Their coverage is right before that pass (full 1, min -1, max 1).
- `accumulator_coverage_fragment` (extracted from the IPSW, not committed) writes no colour: its one
  output is `float2` to **render target 1**, the coverage target itself: `(mask, 0)`. The symbol's
  mask is in the RED channel, and green is reset. The 0499/0500 probe read only green, so "after: 0"
  says nothing about the mask; RT0 is untouched by that pass (the zeros read there are expected).
- In SpringBoard, the `accumulator_color_fragment` draws are large (250x289, 322x1141): Control Center
  platters, not symbols. Their interior colour is low alpha (0.0018 to 0.068), plausible for a material.
- Next (v187/0501): the red channel of the coverage target, before and after the coverage pass.
- B1L-0501: no symbol pass in two captures. iconservicesagent redrew nothing (its symbols are cached), and
  Calculator, on the Mali (186 MB of GPU buffers), drew no RenderBox draw with two targets. The owner
  reports the same hollow symbols in Calculator (×, ÷, +), not in digits or letters (text).
- Next (v188/0502): also RenderBox draws with one target, named with their process and format.
- B1L-0502 (Calculator, 100 s console, `out/logs/console-0502-calculator.txt`, not committed): Calculator
  draws its symbols into 537x487-class passes with three colour targets (RGBA16F, RG32F coverage, RGBA16F)
  and a Depth32Float_Stencil8 attachment (format 260). Only `path_distance_fragment` reached the probe
  (edges, max 0.5, no interior); no `path_interior_fragment`, no accumulator draw, no one-target RenderBox
  draw, and no refused draw or failed job. The accumulator pipeline is made (PIPESHAPE) but no draw of it
  was seen. Open: does RenderBox fill these symbols through the stencil (a draw with no fragment function,
  which the probe cannot name), or are those draws lost before `rwa_render_draw`?

## 11 December 2026: what the 0502 console says about speed and memory

- The GPU's clock is not known. `pll_mhz()` (b2l_mali_core.c) reads `PLL_CON0` at +0x140 of CMU_G3D mapped at
  0x17400000 (the 9810's address). Samsung's 9820 cmucal-sfr.c puts CMU_G3D at **0x18400000**, where +0x140 is
  `PLL_CON0_MUX_CLKCMU_G3D_SWITCH_USER`, and its PLL_G3D elsewhere. So "mhz=26" in `B2L PWR` is a wrong reading,
  not a measurement. ACPM accepted the 650 MHz request at boot (`ret=0`); whether the G76 runs at it is unmeasured.
- Where backboardd's driver calls go (10 s, a busy window): Mali selector 0x7d, the wait for a GPU job: 99 calls,
  1155 ms (about 11.7 ms each); framebuffer selectors 5 and 6: 969 ms and 748 ms; job submits: 3314 calls, 38 ms.
  The commit work loop held 1344 ms in 45 commits (longest 144 ms), 819 ms waited for the driver lock.
  The time "in the kernel" is mostly waiting for the GPU and the panel, not kernel work.
- Memory: backboardd's footprint 1491 MB (1036 MB of its own memory, 264 MB of GPU buffers); Scion measures
  about 250 MB for backboardd on its bridge. To find: what grows.

## À faire (liste du propriétaire, 11 décembre 2026)

Regroupée en chantiers dans `docs/feuille-de-route.md`, qui fait foi pour l'ordre.

Dans l'ordre où le propriétaire les a demandés ; les quatre premiers sont en cours (0503).

1. **Vitesse du GPU** : la vraie fréquence du G76 (compteur de cycles, 0503), puis la corriger si elle est basse.
2. **Icônes en contour** (symboles SF : Centre de contrôle, Calculatrice) : trace complète des dessins (0503).
3. **Mémoire de backboardd** : environ 250 Mo au démarrage, 2 Go après une session ; trouver ce qui grossit (0503).
4. **Météo** : plus de refus d'adresse GPU depuis 0495 ; les données exigent une signature FairPlay (HakiOS :
   pas contournable). Vérifier ce que fait l'app maintenant.
5. **Lampe torche dans iOS** : le noyau sait l'allumer (S2MPB02, B1L-0356) ; il faut `/dev/hakios-torch` et, dans
   `cameracaptured` (service `com.apple.coremedia.flashlight` sous iOS 27), un appareil qui transmet le niveau au
   noyau (modèle : `inject_media.c` de Scion pour iOS 16).
6. **Haptique dans iOS 27** : le pilote du moteur marche, l'« Actuator » du plug-in audio est vu par iOS 27 mais
   jamais démarré. Trouver le chemin qu'iOS 27 utilise (Scion : « not started » sous iOS 27).
7. **Pilote GPU au choix dans `ios-27`** (pas de branche séparée) : garder le pilote actuel (Gallium/panfrost, issu
   du pilote iOS 16.5 de Scion) et ajouter le pilote iOS 27 de Scion (Metal sur Vulkan/PanVK, et leur pilote Metal
   natif `mali-metal`), choisi par un boot-arg. Leur pilote natif vise le G72 (Bifrost v6), le S10 a un G76 (v7).
8. **Modem** : carte SIM, appels, données mobiles (modem Shannon du 9820 ; Scion a `shannon`/`cell` pour le S9).
9. **Capteurs** : rotation de l'écran, gyroscope, accéléromètre (hub de capteurs SSP ; Scion a `ssp` pour le S9).
10. **Luminosité automatique** : capteur de lumière ambiante (par le même hub SSP), relié à la luminosité d'iOS.
11. **Appareil photo** : la caméra entière (capteurs arrière et avant, ISP, aperçu et photos dans iOS). Scion a un
    pilote pour le S9 (`exynos_camera*`, `camera_device.c`, `camera27.c` dans `cameracaptured`) ; les capteurs du S10
    sont différents, à relever dans le device tree de Samsung. La lampe torche (point 5) pourra passer par le même
    appareil.
12. Ensuite : taille de l'interface (440 points), micro (étapes 3 à 6), décodage vidéo matériel.
