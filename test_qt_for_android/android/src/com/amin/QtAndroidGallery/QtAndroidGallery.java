package com.amin.QtAndroidGallery;

import org.qtproject.qt5.android.bindings.QtActivity;
import android.content.Intent;
import android.net.Uri;
import android.provider.MediaStore;
import android.content.ContentValues;
import android.util.Log;
import java.io.InputStream;
import java.io.FileOutputStream;
import java.io.File;

public class QtAndroidGallery extends QtActivity {
    
    private static QtAndroidGallery m_instance;
    private static Uri cameraImageUri = null; // 用于暂存相机的 Uri
    
    private final static int REQUEST_GALLERY = 1;
    private final static int REQUEST_CAMERA = 2;

    public QtAndroidGallery() {
        m_instance = this;
    }

    // 声明 C++ 层的原生回调函数
    public static native void fileSelected(String results);

    // ==========================================
    // 1. 打开相册
    // ==========================================
    public static void openAnImage() {
        try {
            Intent intent = new Intent(Intent.ACTION_GET_CONTENT);
            intent.setType("image/*");
            m_instance.startActivityForResult(intent, REQUEST_GALLERY);
        } catch (Exception e) {
            e.printStackTrace();
            fileSelected("#");
        }
    }

    // ==========================================
    // 2. 打开相机 (彻底解决之前的崩溃)
    // ==========================================
    public static void captureAnImage() {
        try {
            Intent intent = new Intent(MediaStore.ACTION_IMAGE_CAPTURE);
            ContentValues values = new ContentValues();
            values.put(MediaStore.Images.Media.TITLE, "New Picture");
            
            // 使用 ContentResolver 生成 Uri，完美绕过 Android 7.0+ 的 FileProvider 崩溃陷阱
            cameraImageUri = m_instance.getContentResolver().insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, values);
            intent.putExtra(MediaStore.EXTRA_OUTPUT, cameraImageUri);
            
            m_instance.startActivityForResult(intent, REQUEST_CAMERA);
        } catch (Exception e) {
            e.printStackTrace();
            fileSelected("#");
        }
    }

    // ==========================================
    // 3. 处理相册/相机返回的结果
    // ==========================================
    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        
        if (resultCode == RESULT_OK) {
            Uri selectedImageUri = null;
            
            if (requestCode == REQUEST_GALLERY && data != null) {
                selectedImageUri = data.getData();
            } else if (requestCode == REQUEST_CAMERA) {
                selectedImageUri = cameraImageUri;
            }

            if (selectedImageUri != null) {
                // 终极绝杀：把虚拟 Uri 里的图片偷偷拷贝成 App 缓存里的物理文件
                String physicalPath = copyUriToCache(selectedImageUri);
                if (physicalPath != null) {
                    fileSelected(physicalPath); // 把真实的物理路径发给 C++
                } else {
                    fileSelected("#");
                }
            } else {
                fileSelected("#");
            }
        } else {
            // 用户按了返回键取消了操作
            fileSelected("#");
        }
    }

    // ==========================================
    // 4. 工具：将虚拟 Uri 转换为真实的物理文件路径
    // ==========================================
    private String copyUriToCache(Uri uri) {
        try {
            InputStream inputStream = getContentResolver().openInputStream(uri);
            if (inputStream == null) return null;
            
            // 在 App 的私有缓存目录下建一个叫 temp_image.jpg 的文件
            File tempFile = new File(getCacheDir(), "temp_image.jpg");
            FileOutputStream outputStream = new FileOutputStream(tempFile);
            
            byte[] buffer = new byte[4096];
            int bytesRead;
            while ((bytesRead = inputStream.read(buffer)) != -1) {
                outputStream.write(buffer, 0, bytesRead);
            }
            
            inputStream.close();
            outputStream.close();
            
            // 返回绝对物理路径 (例如: /data/user/0/org.qtproject.example/cache/temp_image.jpg)
            return tempFile.getAbsolutePath();
        } catch (Exception e) {
            e.printStackTrace();
            return null;
        }
    }
}