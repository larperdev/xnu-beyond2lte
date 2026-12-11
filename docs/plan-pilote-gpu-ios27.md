# Pilotes GPU iOS 27 : mise à jour d'après Scion (chantier 3 de la feuille de route)

Décision du propriétaire (11 décembre 2026) : le pilote actuel (`hakiosmetal_air.m` + Mesa 25.0.7 Gallium/panfrost,
issu du pilote iOS 16.5 de Scion, commit a6f4bc38) est remplacé par la pile iOS 27 de Scion, avec ses deux moteurs
au choix : le **natif** (`mali-metal`) et **PanVK** (metal2vulkan). Tout dans `ios-27`.

## Ce qu'est la pile iOS 27 de Scion (origin/main f4dc4f88, lue le 11 décembre)

| Pièce | Où chez Scion | Taille | Licence | Rôle |
|---|---|---|---|---|
| Plug-in Metal (frontal) | `tools/ios27/metal2/HotMetal2.mm`, `NativeBridgeMetalFrontend.mm` | 175 Ko + | MIT (dipa-studio) | les objets Metal d'iOS ; appelle l'ABI `nmb_*` |
| Moteur natif | `mali-metal/` (`encoder.c`, `objects.c`, `air.c`, `drm_gpu.c`) | ~600 Ko | MIT (Scion) | l'ABI `nmb_*` en `mmd_*`, directement en tâches Bifrost |
| Moteur PanVK | `tools/ios27/metal2/bridge/` + metal2vulkan (externe, Rust) | ~250 Ko de patchs | GPL-2.0+ ou LGPL-3.0+ | Metal traduit en Vulkan |
| Vulkan | Mesa 26.2.6 PanVK + `tools/ios27/mesa-ios/*.patch` | Mesa externe | MIT | Vulkan sur le Mali |
| Lien au noyau | `tools/ios27/mesa-ios/starbite-drm/` | 1 fichier | MIT | requêtes DRM Panfrost → service `StarbiteMali` |

Le choix du moteur se fait par processus (`/private/var/local/mtl2-native`), avec un repli sur PanVK si le natif
échoue (marqueur `mtl2-native-refused`).

## Écarts avec le S10

1. **GPU** : `mali-metal` est compilé pour Bifrost v6 (G72, `-DPAN_ARCH=6`, refus si `pan_arch != 6`). Le S10 a un
   G76 (Bifrost v7, GPU_ID 0x7211). À adapter : descripteurs v7 (formats sans swizzle, textures, varyings), tuiles,
   le contrôle d'architecture.
2. **Noyau** : `starbite-drm` parle à `StarbiteMali` (sélecteurs = numéro Panfrost - DRM_COMMAND_BASE, GEM_CLOSE
   0x100, LOG 0x102, SURFACE 0x103, IMPORT_HOST 0x104, ASYNC 0x105, WAIT_IDLE 0x106, SUBMIT_SEQ 0x107, WAIT_SEQ
   0x108). Notre `HakiosMali` prend les numéros DRM bruts (0x40..0x48, GEM_CLOSE 0x09) et a SURFACE 0x7e, WAIT 0x7d,
   SURFACE_SEQ 0x7c. Manquent chez nous : IMPORT_HOST (mémoire d'un processus comme tampon GPU), ASYNC, WAIT_IDLE,
   SUBMIT_SEQ/WAIT_SEQ (proches de notre WAIT par numéro).
3. **Outils** : Mesa 26.2.6 (pas dans le dépôt, à télécharger), Rust et metal2vulkan pour PanVK (pas installés).

## Étapes (une par build, chacune testée)

### Natif d'abord (pas de Rust)

- [ ] N1. Mesa 26.2.6 pour le Mac et pour iOS (scripts de Scion) ; `mali-metal` compilé et testé sur le Mac
      (`make test`, faux GPU) avec `PAN_ARCH=7` et le GPU_ID du G76 ; corriger les descripteurs v6 → v7.
- [ ] N2. Lien au noyau : `starbite-drm` vers `HakiosMali` (nom du service, sélecteurs), et les appels manquants
      dans `B2LMaliService.cpp` (IMPORT_HOST, SUBMIT_SEQ/WAIT_SEQ, WAIT_IDLE, ASYNC).
- [ ] N3. `mmtest` sur le téléphone : `device`, `clear`, `triangle`, comparés à l'image de référence du processeur.
- [ ] N4. Le frontal (`HotMetal2.mm` + `NativeBridgeMetalFrontend.mm`) à la place de `hakiosmetal_air.m` dans notre
      plug-in ; backboardd en natif ; repli et marqueurs.
- [ ] N5. SpringBoard puis les apps en natif ; mesures (fluidité, mémoire de backboardd, icônes, Safari).

### Comment le natif tourne sans PanVK au début

Chez Scion, le frontal appelle l'ABI `nmb_*` par une table (`gen-native-dispatch.py`) qui commence sur le pont
PanVK ; `libmali_metal.dylib` la remplace pour les processus listés dans `/var/local/mtl2-native`, et un refus ou un
travail GPU en échec renvoie le processus au pont au lancement suivant (marqueur `mtl2-native-refused`). Sans le pont
(Rust, PanVK, pas encore là), notre repli est l'ancien pilote : notre chargeur `b2l_metal_plugin.m` choisit par
processus entre l'ancien `hakiosmetal` et le nouveau frontal + `libmali_metal`, avec le même marqueur. Le pont reste
une table de refus tant que PanVK n'est pas là.

### Fait

- 71b7896 : `IMPORT_HOST` dans HakiosMali (requête 0x7b, même structure que StarbiteMali) et
  `starbite_drm_import_host()` dans `hakios-drm`. Le reste de ce que `mali-metal` appelle (`drmOpenWithType`,
  `drmIoctl` Panfrost, sync objects sur numéros de travaux, `drmCloseBufferHandle`) existait déjà. Une différence :
  chez nous l'adresse d'un tampon vient de `hakios_drm_map()`, pas du champ `offset` de MMAP_BO.

### PanVK ensuite

- [ ] P1. Rust (cible `aarch64-apple-ios`), metal2vulkan à la révision de Scion et leurs patchs ; le pont.
- [ ] P2. Mesa 26.2.6 PanVK pour iOS avec leurs patchs, sur le même `starbite-drm`.
- [ ] P3. Le boot-arg / marqueur qui choisit natif ou PanVK ; mesures comparées.

### Retrait

- [ ] R1. Quand le natif et PanVK tiennent : retirer `hakiosmetal_air.m`, `gpu/mesa/air` et Mesa 25.0.7 du plug-in.

## Mesures de 0504 (11 décembre, ancien pilote)

- **Fréquence du GPU** : 650 MHz, mesurée par son compteur de cycles (662 M cycles par 1 018 ms, stable), près du
  maximum du G76 sur le 9820. Le GPU n'est pas lent ; il est occupé 0 à 130 ms par seconde. La lenteur est du côté
  processeur (pilote). (La mesure « MHz pendant l'occupation » est fausse : le compteur tourne tant que le GPU est
  alimenté, pas seulement pendant les travaux.)
- **Mémoire de backboardd** : de 116 Mo à 1 264 Mo en une minute de capture ; malloc 1 056 Mo en 2,2 millions de
  blocs, alors que les objets GPU vivants sont peu nombreux (3 tampons, 3 textures, 20 command buffers, 95
  pipelines). La fuite est dans le code processeur de l'ancien pilote (Mesa/Gallium), que le pilote natif remplace.

## Ce qui reste du pilote actuel

Le noyau (HakiosMali, carte d'adresses GPU, fréquence) sert aux deux moteurs. Les sondes de 0499-0503 (icônes,
mémoire) servent de référence pour vérifier les nouveaux moteurs.
