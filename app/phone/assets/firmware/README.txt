Band software that travels inside the phone app.

Put the signed image of the band here under this name, then build the app:

    loop0.signed.bin

It is the file zephyr.signed.bin that `west build --sysbuild` writes for firmware/app: an MCUboot image, signed with the key the bands were made with.
The app reads the version from the file itself. The band checks the signature; the app cannot.

Without that file the app says "No update in this app" and offers nothing.
