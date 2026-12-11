# Feuille de route iOS 27 sur le Galaxy S10 (à partir du 11 décembre 2026)

Le fil directeur : un chantier à la fois, dans cet ordre. Les tâches d'un même chantier vont ensemble parce qu'elles
touchent le même matériel ou le même code, et se testent dans le même essai. Chaque étape est un build, flashé
avec l'accord du propriétaire ; un chantier est fini quand le propriétaire l'a vu marcher sur le téléphone.

Les durées sont des estimations, à revoir à chaque mesure.

| # | Chantier | Contient | Pourquoi à ce rang | Estimation |
|---|---|---|---|---|
| 1 | GPU : vitesse et mémoire | fréquence réelle, fuite de backboardd, attentes du pilote | tout l'affichage en dépend | 2 à 5 jours |
| 2 | GPU : rendu correct | icônes en contour, Safari sur GPU, Calendrier noir | même pilote, mêmes traces | 2 à 5 jours |
| 3 | Pilote GPU au choix | pilote actuel ou pilote iOS 27 de Scion, par boot-arg | décidé par les mesures de 1 et 2 | 2 à 4 semaines |
| 4 | Lampe et vibreur dans iOS | lampe torche, haptique iOS 27 | pilotes noyau déjà là, il manque le lien à iOS | 2 à 4 jours |
| 5 | Capteurs | rotation, accéléromètre, gyroscope, lumière, luminosité auto | un seul hub de capteurs (SSP) | 1 à 2 semaines |
| 6 | Affichage | taille de l'interface (440 points), agrandissement par le DECON | indépendant, gros confort | 1 à 3 jours |
| 7 | Micro | étapes 3 à 6 du plan micro | codec déjà joint | 3 à 6 jours |
| 8 | Média | appareil photo, décodage vidéo matériel (MFC) | même chaîne ISP/IOMMU, même service iOS | 3 à 6 semaines |
| 9 | Modem | SIM, données mobiles, appels, SMS | le plus gros, le moins documenté | plusieurs semaines |
| — | Applications | Météo, App Store, Bourse, téléchargements Safari, captures d'écran | au fil de l'eau, entre deux chantiers | — |

## 1. GPU : vitesse et mémoire (en cours : 0503)

- [ ] Lire la vraie fréquence du G76 (compteur de cycles du GPU, registres CMU du 9820 à 0x18400000).
- [ ] Si elle est basse : la régler par ACPM (cal_id G3D) ou par le CMU, vérifier au compteur, mesurer la fluidité.
- [ ] Mémoire de backboardd (250 Mo → 2 Go) : lire le rapport B2L MEM (objets vivants, malloc), trouver ce qui
      s'accumule, le libérer.
- [ ] Attentes du pilote : le verrou du pilote Metal (819 ms d'attente en 10 s), les envois jusqu'à 144 ms.
- [ ] Mesure avant/après : images par seconde sur l'écran d'accueil, le Centre de contrôle, une app.

## 2. GPU : rendu correct

- [ ] Icônes : lire la trace des dessins de la Calculatrice (0503), trouver où l'intérieur se perd, corriger.
- [ ] Safari sur GPU (`b2l_gpu_webkit`) : pages blanches ou pas, corriger le défaut.
- [ ] Calendrier noir : trace du même genre sur MobileCal.

## 3. Pilote GPU au choix (dans `ios-27`, pas de branche séparée)

- [ ] Décider d'après 1 et 2 : si notre pilote reste lent ou faux, passer au pilote iOS 27 de Scion.
- [ ] Mesa 26.2.6 avec PanVK pour iOS, la couche entre Mesa et notre service Mali (comme leur `starbite-drm`).
- [ ] metal2vulkan (Rust, leurs patchs) et leur couche Metal ; leur pilote natif `mali-metal` adapté du G72 au G76.
- [ ] Un boot-arg choisit le pilote (actuel, Vulkan, natif) ; les deux jeux dans SYSTEM.
- [ ] Licences : garder le code GPL/LGPL à part du code BSD.

## 4. Lampe et vibreur dans iOS

- [ ] Lampe torche : `/dev/hakios-torch` dans le noyau (S2MPB02, déjà piloté au démarrage, B1L-0356), avec limite
      de durée et extinction sûre.
- [ ] Bibliothèque injectée dans `cameracaptured` (service `com.apple.coremedia.flashlight`) : un faux appareil
      photo dont le niveau de torche va au noyau (modèle : `inject_media.c` de Scion, iOS 16).
- [ ] Haptique : trouver le chemin qu'iOS 27 utilise (l'« Actuator » du plug-in audio n'est jamais démarré), le
      brancher sur `/dev/hakios-haptic`.
- [ ] Essai : bouton lampe du Centre de contrôle, interrupteurs des Réglages, clavier.

## 5. Capteurs (hub SSP)

- [ ] Relever le hub de capteurs du S10 dans le device tree de Samsung (SSP, capteurs exacts, bus, firmware).
- [ ] Porter le pilote SSP de Scion (S9) ; lire accéléromètre et gyroscope dans le journal.
- [ ] Les présenter à iOS (HID ou service attendu par `locationd`/CoreMotion) : rotation de l'écran.
- [ ] Capteur de lumière ambiante, relié à CoreBrightness : luminosité automatique.

## 6. Affichage

- [ ] Agrandissement par le contrôleur d'affichage (plan DECON), zero-copy gardé.
- [ ] Taille logique 1320 x 2787 (440 points) dans le chargeur ; vérifier la taille des éléments.

## 7. Micro

- [ ] Étape 3 : horloges du codec (FLL). Étape 4 : niveau du micro dans le journal.
- [ ] Étape 5 : quelques secondes enregistrées vers le Mac. Étape 6 : `/dev/hakios-mic`, le micro dans iOS.

## 8. Média

- [ ] Appareil photo : capteurs du S10 (device tree), alimentation et identifiant d'abord, puis un flux, puis
      l'appareil dans `cameracaptured` (modèle : `camera27.c` de Scion). La lampe torche peut passer par lui.
- [ ] Décodage vidéo : bloc MFC du 9820 (état d'alimentation à corriger), firmware, IOMMU, décodage, VideoToolbox.

## 9. Modem

- [ ] Relever le modem du S10 (Shannon, interface CP, firmware) et ce que Scion a pour le S9.
- [ ] Démarrage du modem, puis SIM, puis données, puis appels et SMS, chacun vers le service iOS qu'il attend.

## Applications (au fil de l'eau)

- [ ] Météo : capture pendant l'ouverture ; les données exigent FairPlay (HakiOS : pas contournable).
- [ ] App Store, Bourse : chargement infini. Téléchargements Safari. Captures d'écran absentes de Photos.
