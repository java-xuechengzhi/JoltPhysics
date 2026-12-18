export const nativeConfigure: (resourceMgr: object, filesDir: string, surfaceId: string) => boolean;
export const nativeResize: (width: number, height: number) => boolean;
export const nativeTouch: (action: number, id: number, x: number, y: number) => boolean;
export const nativeKey: (keyCode: number, pressed: boolean) => boolean;
export const nativeZoom: (delta: number) => boolean;
export const nativeStart: (sceneName: string) => boolean;
export const nativeQuit: () => boolean;
