<p align="center"><img src="images/banniere.jpg" alt="StormworkVR : un sauveteur, casque VR sur la tête, barre un bateau dans la tempête" width="100%"></p>

<p align="center"><a href="README.md">English</a> · <b>Français</b></p>

# StormworkVR

**Prenez la barre de vos propres mains.** StormworkVR est un mod VR gratuit pour *Stormworks: Build and Rescue*. Montez à bord, tournez la clé, saisissez la barre et partez dans la tempête. Le but : ne plus jamais toucher au clavier ni à la souris.

> **[Télécharger la version 1.0](../../releases/latest)**, gratuite, pour Windows et SteamVR. C'est la première version publique : si quelque chose ne va pas, utilisez les formulaires plus bas.

![En vol au-dessus de la côte, une main sur le manche de l'hélicoptère, ses propres bras et jambes visibles](images/helicoptere.jpg)

## Ce que vos mains peuvent faire

| Action | Ce que vous prenez en main |
|---|---|
| **Conduire et piloter** | barre de bateau, volant, guidon, manches d'avion et d'hélicoptère, poignées, siège spatial. Dans un cockpit, le pouce droit donne les gaz et le palonnier, et vous regardez autour de vous avec la tête |
| **Actionner** | boutons, clé, manette des gaz, pavé numérique, manivelle, pompe à main, vanne |
| **Se déplacer** | grimper aux échelles, nager et plonger, se hisser à bord depuis l'eau, ouvrir portes et trappes |
| **Porter** | lampe, radio, outils : un objet dans l'étui de chaque hanche, le reste dans les compartiments d'un sac à dos que l'on tient ouvert, et l'on se les passe d'une main à l'autre |
| **Se servir** | jumelles que l'on lève devant ses yeux, télécommande tenue à plat, armes que l'on vise par leur mire ou leur point rouge et recharge à la main ; un rond montre où reposer chaque objet |

## Ce que l'on ressent

- **Vous avez un corps.** Un corps d'adulte normal, aux couleurs de votre personnage, qui suit vos gestes, avec une ceinture et un sac à dos vraiment accrochés dessus. Vous préférez de simples gants ? Un réglage suffit.
- **Vos mains ont du poids.** Les murs les arrêtent, elles se referment sur ce qu'elles tiennent, et les manettes font sentir le contact.
- **Le cockpit penche, pas votre estomac.** Inclinez un hélicoptère : la cabine reste en place autour de vous, et c'est l'horizon qui bascule dehors.
- **L'eau résiste.** La paume à plat vous fait avancer, la tranche fend l'eau. Vous glissez, vous plongez, et vous sentez le courant dans vos mains.
- **Tout est sur votre avant-bras.** Carte, menus du jeu, clavier et réglages tiennent sur une tablette attachée au bras gauche. Rien ne flotte devant vous, sauf si vous le demandez.
- **Vous pouvez construire en VR.** L'établi s'ouvre dans une grande fenêtre nette : visez pour poser une pièce, tournez autour de votre engin avec les sticks, pivotez les pièces, annulez, copiez, effacez.
- **VR ou écran, quand vous voulez.** Ctrl+Tab passe de l'un à l'autre.
- **Vos touches sont respectées.** Si vous avez changé les commandes dans Stormworks, le mod envoie les vôtres.
- **Votre jeu reste intact.** Aucun fichier du jeu n'est modifié. Le mod se charge en mémoire et disparaît quand le jeu se ferme.

| À la barre | Sur votre avant-bras | Dans vos mains |
|---|---|---|
| ![Une barre de bateau tenue à deux mains](images/barre.jpg) | ![La tablette attachée à l'avant-bras gauche, un doigt prêt à la toucher](images/tablette.jpg) | ![Une télécommande tenue à plat, à deux mains, au-dessus d'un établi](images/objets.jpg) |

## Où en est le mod

| État | Fonctions |
|---|---|
| Essayé dans un vrai casque | marche, sauts, nage, échelles, sortie de l'eau, portes à roue, clé, barre de bateau, volant, corps visible, tablette à l'avant-bras et menus, passage d'un objet de main en main, jumelles, armes, conduite et vol aux sticks, image plus nette, à la forme de votre casque |
| Nouveau dans la version 1.0, vu dans le jeu avec un casque simulé | construction à l'établi, menus en anglais |
| Vu aussi avec un casque simulé, pas encore porté | vol avec la main sur le manche, guidon, siège spatial, recharge d'une arme, manivelle, pompe, vanne, porte coulissante |
| Reste à faire | plus d'images par seconde, essayer le multijoueur |

## Installer

1. Téléchargez `StormworkVR-1.0.0.zip` depuis la [dernière version](../../releases/latest) et extrayez tout le dossier où vous voulez.
2. Ouvrez SteamVR, puis lancez `StormworkVR.exe`. Il démarre Stormworks par Steam et charge le mod.
3. Mettez votre casque. Ctrl+Tab passe de la VR à l'écran, et retour.

Windows ou votre antivirus peut vous avertir : le programme n'est pas signé, et il charge un module dans le jeu. Ne le téléchargez que sur cette page. Pour retirer le mod, supprimez son dossier.

## Ce qu'il vous faut

- *Stormworks: Build and Rescue* sur Steam, Windows 64 bits
- SteamVR et un casque compatible avec deux manettes
- Une carte graphique solide : le jeu est dessiné deux fois, une par œil

Essayé avec un Meta Quest 3S par Steam Link et une GeForce RTX 5060 portable. Les autres casques n'ont pas été vérifiés. Le mod parle français et anglais.

**Le multijoueur n'a pas été essayé.** Sur le serveur d'un autre, demandez-lui d'abord.

**Fermez tout jeu protégé par un anti-triche** avant de lancer le mod.

## Stormworks a été mis à jour ?

Continuez à jouer en VR : le mod n'est lié à aucune version du jeu et n'en refuse aucune. Si une mise à jour casse quelque chose, [dites-le-moi avec ce formulaire](../../issues/new?template=incompatible.yml) et je mettrai le mod à jour. Dernière version vérifiée : v1.15.33.

La première ligne de `swvr_hook.log`, à côté du mod, donne la version du mod et celle du jeu. Joignez ce fichier : il montre presque toujours ce qui a changé.

Un autre souci ? [Signalez un défaut](../../issues/new?template=defaut.yml).

## Lire ou compiler le code

Le code source de la version publiée est dans ce dépôt, pour que chacun puisse vérifier ce que fait le programme. Les commentaires sont en français. Il reste sous [licence](LICENSE) : vous pouvez le lire, le compiler et le modifier pour vous, pas le redistribuer.

Pour le compiler sous Windows, avec Visual Studio 2022 ou plus récent et ses outils C++ et CMake :

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

Vous obtenez `StormworkVR.exe` et `swvr_hook.dll` dans `build/Release`.

## Soutenir le créateur

Le mod est gratuit et complet pour tous. Un don récompense le travail de son auteur : il est facultatif et ne débloque rien.

[PayPal](https://www.paypal.com/donate/?hosted_button_id=LCNUQKQAJL5VS) · [Patreon](https://www.patreon.com/harmonyfidelis)

Les dons vont à l'auteur du mod, pas à Geometa, qui n'est pas lié à ce projet.

## Droits

© 2026 Jérémy Salettes-Wozniak. Tous droits réservés, voir la [licence](LICENSE).

Projet indépendant, ni affilié à Geometa ni approuvé par Geometa. *Stormworks: Build and Rescue* est une marque de son propriétaire. La bannière et le logo sont des illustrations faites avec un générateur d'images par IA ; les autres images ont été prises dans le jeu ; le bateau est l'œuvre de Peter Morin. Modèle de main : [WebXR Input Profiles](https://github.com/immersive-web/webxr-input-profiles), licence MIT.
