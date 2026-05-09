import { createApp } from 'vue';
import { Button, Modal, Segmented, Select, Tooltip } from 'ant-design-vue';
import App from './App.vue';
import 'ant-design-vue/dist/reset.css';
import './styles.scss';

createApp(App)
  .use(Button)
  .use(Modal)
  .use(Segmented)
  .use(Select)
  .use(Tooltip)
  .mount('#app');
