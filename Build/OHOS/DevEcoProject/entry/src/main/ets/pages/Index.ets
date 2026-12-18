import { common } from '@kit.AbilityKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import { BusinessError } from '@kit.BasicServicesKit';
import samples from 'libsamples.so';
import { SCENES } from './SceneOptions';

const DOMAIN: number = 0x3200;
const TAG: string = 'JoltSamples';

// EKey enum values (from TestFramework/Input/Keyboard.h)
const KEY_P: number = 17;      // 暂停 / 继续
const KEY_O: number = 16;      // 单步
const KEY_SPACE: number = 38;  // 抓取物体（按住）
const KEY_ESC: number = 41;    // 返回上级菜单
const KEY_R: number = 19;      // 重置场景

@Entry
@Component
struct Index {
  @State status: string = '选择场景后点「启动」';
  @State selectedIndex: number = 0;
  @State running: boolean = false;
  @State paused: boolean = false;
  @State pinching: boolean = false;
  private lastPinchScale: number = 1.0;
  private configured: boolean = false;
  private controller: XComponentController = new XComponentController();

  private errMsg(err: object): string {
    const e = err as BusinessError;
    return 'code=' + e.code + ' msg=' + e.message;
  }

  private configure(): void {
    if (this.configured) return;
    try {
      const context = getContext(this) as common.UIAbilityContext;
      const surfaceId = this.controller.getXComponentSurfaceId();
      if (!surfaceId) return;
      this.configured = samples.nativeConfigure(context.resourceManager, context.filesDir, surfaceId);
    } catch (err) {
      this.status = '初始化失败: ' + this.errMsg(err);
      hilog.error(DOMAIN, TAG, 'nativeConfigure failed: %{public}s', this.errMsg(err));
    }
  }

  private tapKey(key: number): void {
    try {
      samples.nativeKey(key, true);
      samples.nativeKey(key, false);
    } catch (err) {
      hilog.error(DOMAIN, TAG, 'nativeKey failed: %{public}s', this.errMsg(err));
    }
  }

  private start(): void {
    this.configure();
    if (!this.configured) {
      this.status = 'Surface 尚未就绪，请稍候再点';
      return;
    }
    const scene = SCENES[this.selectedIndex].value;
    try {
      const ok = samples.nativeStart(scene);
      this.running = ok;
      this.paused = false;
      this.status = ok
        ? ('运行中: ' + SCENES[this.selectedIndex].label)
        : '启动失败: surface 未就绪';
    } catch (err) {
      this.status = '启动失败: ' + this.errMsg(err);
      hilog.error(DOMAIN, TAG, 'nativeStart failed: %{public}s', this.errMsg(err));
    }
  }

  private quit(): void {
    try {
      samples.nativeQuit();
      this.running = false;
      this.paused = false;
      this.status = '已退出，可重新选择场景后启动';
    } catch (err) {
      this.status = '退出失败: ' + this.errMsg(err);
    }
  }

  private togglePause(): void {
    this.tapKey(KEY_P);
    this.paused = !this.paused;
  }

  build() {
    Column() {
      Text('Jolt Physics Samples - HarmonyOS')
        .fontSize(16)
        .fontWeight(FontWeight.Bold)
        .margin({ top: 6, bottom: 2 })

      Text(this.status)
        .fontSize(11)
        .fontColor('#666666')
        .margin({ bottom: 4 })

      Row() {
        Text('场景:').fontSize(13).width(40)
        Select(SCENES)
          .selected(this.selectedIndex)
          .onSelect((index: number) => { this.selectedIndex = index; })
          .width('84%')
          .height(32)
      }
      .margin({ bottom: 5 })

      Row() {
        Button('启动').onClick(() => this.start()).layoutWeight(1).height(34).fontSize(13)
        Button('退出').onClick(() => this.quit()).layoutWeight(1).height(34).fontSize(13).margin({ left: 6 })
      }
      .margin({ bottom: 5 })

      // 移动端操作按钮：把 PC 键盘快捷键做成可触控按钮
      Row() {
        Button(this.paused ? '继续' : '暂停').onClick(() => this.togglePause())
          .layoutWeight(1).height(34).fontSize(12).backgroundColor('#2E7D32')
        Button('单步').onClick(() => this.tapKey(KEY_O))
          .layoutWeight(1).height(34).fontSize(12).margin({ left: 4 })
        Button('重置').onClick(() => this.tapKey(KEY_R))
          .layoutWeight(1).height(34).fontSize(12).margin({ left: 4 })
        Button('菜单').onClick(() => this.tapKey(KEY_ESC))
          .layoutWeight(1).height(34).fontSize(12).margin({ left: 4 }).backgroundColor('#C62828')
      }
      .margin({ bottom: 5 })

      XComponent({ id: 'jolt_xcomponent', type: 'surface', controller: this.controller })
        .onLoad(() => { this.configure(); })
        .onAreaChange((oldValue: Area, newValue: Area) => {
          try {
            samples.nativeResize(Number(newValue.width), Number(newValue.height));
          } catch (err) {
            hilog.error(DOMAIN, TAG, 'nativeResize failed: %{public}s', this.errMsg(err));
          }
        })
        .onTouch((event: TouchEvent) => {
          // 双指捏合时交给 PinchGesture 处理，避免同时触发单指旋转
          if (this.pinching || event.touches.length > 1) return;
          const t = event.touches[0];
          if (t == null) return;
          let action = 2;
          if (event.type === TouchType.Down) action = 0;
          else if (event.type === TouchType.Up) action = 1;
          else if (event.type === TouchType.Cancel) action = 3;
          try {
            samples.nativeTouch(action, t.id, vp2px(t.x), vp2px(t.y));
          } catch (err) {
            hilog.error(DOMAIN, TAG, 'nativeTouch failed: %{public}s', this.errMsg(err));
          }
        })
        .gesture(
          PinchGesture({ fingers: 2 })
            .onActionStart(() => {
              this.pinching = true;
              this.lastPinchScale = 1.0;
            })
            .onActionUpdate((event: PinchGestureEvent) => {
              // event.scale 是相对起点比例，取增量驱动相机推进/后退
              const delta = (event.scale - this.lastPinchScale) * 120.0;
              this.lastPinchScale = event.scale;
              try {
                samples.nativeZoom(delta);
              } catch (err) {
                hilog.error(DOMAIN, TAG, 'nativeZoom failed: %{public}s', this.errMsg(err));
              }
            })
            .onActionEnd(() => { this.pinching = false; })
            .onActionCancel(() => { this.pinching = false; })
        )
        .width('100%')
        .layoutWeight(1)
        .backgroundColor('#101828')
    }
    .width('100%')
    .height('100%')
    .padding({ left: 10, right: 10 })
  }
}
