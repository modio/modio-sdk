package com.modio.modiosdk;

import android.app.Activity;
import android.util.Log;

import java.io.File;
import java.security.KeyStore;
import java.security.cert.Certificate;
import java.util.ArrayList;
import java.util.Enumeration;

import androidx.annotation.Keep;

@Keep
public class Modio {
    private static final String TAG = "modio";
    private final Activity _context;
    private boolean bUseExternalStorageForMods = true;

    @Keep
    public Modio(Activity context, boolean bUseExternalStorageForMods)
    {
        _context = context;
        this.bUseExternalStorageForMods = bUseExternalStorageForMods;
        deleteLegacyCertificate();
    }

    /**
     * Returns all Root Certs from the device's system trust store for mbedtls's cert functionality. 
     * User-installed certs are deliberately excluded.
     */
    @Keep
    public byte[][] getSystemRootCertificates()
    {
        ArrayList<byte[]> roots = new ArrayList<>();
        try {
            KeyStore store = KeyStore.getInstance("AndroidCAStore");
            store.load(null, null);

            Enumeration<String> aliases = store.aliases();
            while (aliases.hasMoreElements()) {
                String alias = aliases.nextElement();
                if (!alias.startsWith("system:")) {
                    continue;
                }
                try {
                    Certificate certificate = store.getCertificate(alias);
                    if (certificate != null) {
                        roots.add(certificate.getEncoded());
                    }
                }
                catch (Exception e) {
                    Log.w(TAG, "Skipping unreadable root certificate " + alias, e);
                }
            }
        }
        catch (Exception e) {
            Log.e(TAG, "Could not read the AndroidCAStore trust store", e);
            return new byte[0][];
        }
        return roots.toArray(new byte[0][]);
    }

    @Keep
    public String getInternalStorageDirectory()
    {
        return _context.getFilesDir().getAbsolutePath() + "/";
    }

    @Keep
    public String getExternalStorageDirectory()
    {
        if (!bUseExternalStorageForMods) {
            return getInternalStorageDirectory();
        }
        File externalDir = _context.getExternalFilesDir(null);
        if (externalDir != null) {
            return externalDir.getAbsolutePath() + "/";
        } else {
            // Fallback to internal if external is unavailable
            return getInternalStorageDirectory();
        }
    }

    /** Removes the certificate file older SDK versions copied to the device. */
    private void deleteLegacyCertificate()
    {
        try {
            File legacy = new File(_context.getFilesDir(), "Certificates/modio.crt");
            if (legacy.exists() && !legacy.delete()) {
                Log.w(TAG, "Could not delete legacy certificate " + legacy);
            }
        }
        catch (Exception e) {
            Log.w(TAG, "Could not delete legacy certificate", e);
        }
    }
}
